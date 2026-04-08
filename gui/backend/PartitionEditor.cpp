#include "PartitionEditor.hpp"
#include "Async.hpp"

// import instlib
#include "cachyos/disk.hpp"

// import gucc
#include "gucc/bootloader.hpp"
#include "gucc/ranges_utils.hpp"
#include "gucc/string_utils.hpp"
#include "gucc/system_query.hpp"

#include <algorithm>  // for clamp, ranges::sort, ranges::find
#include <numeric>    // for midpoint
#include <ranges>     // for ranges::views
#include <tuple>      // for ignore
#include <utility>    // for move, exchange, cmp_equal, cmp_less

#include <QLocale>

using namespace Qt::StringLiterals;
using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

namespace planner = cachyos::installer::partition_planner;
using cachyos::installer::PartitionOp;
using cachyos::installer::StagedMount;
using Kind = PartitionOp::Kind;

constexpr std::uint64_t kMiB = 1024ULL * 1024ULL;

struct Segment {
    std::uint32_t number{};
    std::uint64_t start{};
    std::uint64_t end{};
    std::string device;
    std::string fstype;
    std::string label;
    std::uint64_t used{};
    bool created{};
};

// The table and its free space once the ops ran, and the device each Create makes.
struct Replay {
    std::vector<Segment> table;
    std::vector<planner::FreeSpaceRegion> free;
    std::vector<std::string> created;
};

[[nodiscard]] auto qs(const std::string& value) -> QString {
    return QString::fromStdString(value);
}

// IEC units, matching Format.js on the QML side: "16.0 MiB", "953.9 GiB".
[[nodiscard]] auto human_size(std::uint64_t bytes) -> QString {
    return QLocale::c().formattedDataSize(static_cast<qint64>(bytes), 1, QLocale::DataSizeIecFormat);
}

[[nodiscard]] auto has_flag(std::string_view flags, std::string_view flag) -> bool {
    return std::ranges::contains(gucc::utils::make_split_view(flags, ','), flag,
        [](std::string_view entry) { return gucc::utils::trim(entry); });
}

[[nodiscard]] auto is_esp(const planner::PartitionEntry& part) -> bool {
    return has_flag(part.flags, "esp") || part.part_type == "EFI System";
}

[[nodiscard]] auto is_shrinkable(std::string_view fstype) -> bool {
    return fstype == "ext4" || fstype == "ntfs";
}

// dm-crypt name per mountpoint: "/" -> cryptroot, "/home" -> crypthome
[[nodiscard]] auto mapper_name(std::string_view mountpoint) -> std::string {
    while (mountpoint.starts_with('/')) {
        mountpoint.remove_prefix(1);
    }
    std::string base{mountpoint};
    std::ranges::replace(base, '/', '_');
    return "crypt" + (base.empty() ? "root"s : base);
}

[[nodiscard]] auto replay(const planner::DiskSnapshot& disk, const std::vector<PartitionOp>& ops) -> Replay {
    Replay out{
        .table   = disk.partitions | std::ranges::views::transform([](const planner::PartitionEntry& part) {
            return Segment{.number = part.number, .start = part.start_bytes, .end = part.end_bytes, .device = part.device, .fstype = part.fstype, .label = part.label, .used = part.used_bytes};
        }) | std::ranges::to<std::vector<Segment>>(),
        .free    = {},
        .created = {},
    };

    for (const auto& op : ops) {
        auto segment     = std::ranges::find(out.table, op.number, &Segment::number);
        const bool found = segment != out.table.end() && op.kind != Kind::Create && op.kind != Kind::NewTable;
        switch (op.kind) {
        case Kind::NewTable:
            out.table.clear();
            break;
        case Kind::Create: {
            std::uint32_t number{1};
            while (std::ranges::contains(out.table, number, &Segment::number)) {
                ++number;
            }
            auto device = gucc::disk::insert_partition_number(disk.device, number);
            out.created.push_back(device);
            out.table.push_back({.number = number, .start = op.start_bytes, .end = op.end_bytes, .device = std::move(device), .fstype = op.fstype, .label = op.label, .created = true});
            break;
        }
        case Kind::Delete:
            if (found) {
                out.table.erase(segment);
            }
            break;
        case Kind::Resize:
            if (found && op.end_bytes > segment->start && op.end_bytes < segment->end) {
                segment->end = op.end_bytes;
            }
            break;
        case Kind::Format:
            if (found) {
                segment->fstype = op.fstype;
                segment->label  = op.label;
                segment->used   = 0;
            }
            break;
        case Kind::SetLabel:
            if (found) {
                segment->label = op.label;
            }
            break;
        case Kind::SetFlag:
            break;
        }
    }

    std::ranges::sort(out.table, {}, &Segment::start);
    out.free = planner::free_regions(disk.size_bytes, out.table | std::ranges::views::transform([](const Segment& segment) {
        return planner::PartitionEntry{.number = segment.number, .start_bytes = segment.start, .end_bytes = segment.end, .size_bytes = segment.end - segment.start + 1};
    }) | std::ranges::to<std::vector<planner::PartitionEntry>>());
    return out;
}

[[nodiscard]] auto describe(const PartitionOp& op, std::string_view device) -> QString {
    switch (op.kind) {
    case Kind::NewTable:
        return u"New %1 partition table on %2 (erases every partition)"_s.arg(qs(op.table_type).toUpper(), QString::fromUtf8(device));
    case Kind::Delete:
        return u"Delete partition %1"_s.arg(op.number);
    case Kind::Resize:
        return u"Shrink partition %1 to %2"_s.arg(op.number).arg(human_size(op.size_bytes));
    case Kind::Create:
        return u"Create a %1 partition%2"_s.arg(human_size(op.end_bytes - op.start_bytes + 1), op.fstype.empty() ? QString{} : u" (%1)"_s.arg(qs(op.fstype)));
    case Kind::Format:
        return u"Format partition %1 as %2"_s.arg(op.number).arg(qs(op.fstype));
    case Kind::SetFlag:
        return u"Turn flag %1 %2 on partition %3"_s.arg(qs(op.flags), op.flag_state ? u"on"_s : u"off"_s).arg(op.number);
    case Kind::SetLabel:
        return u"Label partition %1 \"%2\""_s.arg(op.number).arg(qs(op.label));
    }
    return {};
}

[[nodiscard]] auto describe(const StagedMount& mount) -> QString {
    auto line = u"Mount %1 at %2 (%3"_s.arg(qs(mount.device), qs(mount.mountpoint), qs(mount.fstype));
    if (mount.format_requested) {
        line += u", format"_s;
    }
    if (mount.luks) {
        line += u", LUKS"_s;
    }
    return line + u')';
}

}  // namespace

PartitionEditor::PartitionEditor(cachyos::installer::InstallerConfig& config, gucc::bootloader::BootloaderType bootloader, QObject* parent)
  : QObject(parent), m_config(config), m_bootloader(bootloader) {
    rebuild();
}

void PartitionEditor::setEfi(bool efi) {
    if (m_efi != efi) {
        m_efi = efi;
        rebuild();
    }
}

void PartitionEditor::setBootloader(gucc::bootloader::BootloaderType bootloader) {
    if (m_bootloader != bootloader) {
        m_bootloader = bootloader;
        rebuild();
    }
}

void PartitionEditor::setManualModesAllowed(bool allowed) {
    m_manualModesAllowed = allowed;
    if (!allowed) {
        setMode(Mode::Erase);
    }
}

void PartitionEditor::refreshDisks() {
    m_loadingDisks = true;
    emit disksChanged();
    run_async(this, [] { return gucc::disk::list_disks().value_or(std::vector<gucc::disk::DiskInfo>{}); }, [this](const std::vector<gucc::disk::DiskInfo>& found) {
            m_disks = found | std::ranges::views::transform([](const gucc::disk::DiskInfo& info) {
                return Disk{.device = info.device, .model = info.model.value_or(""), .size = info.size, .table_type = info.pttype.value_or("")};
            }) | std::ranges::to<std::vector<Disk>>();
            m_diskRows = m_disks | std::ranges::views::transform([](const Disk& disk) {
                const auto model = disk.model.empty() ? QString{} : u" — "_s + qs(disk.model);
                return QVariant{QVariantMap{{u"key"_s, qs(disk.device)}, {u"name"_s, u"%1%2 (%3)"_s.arg(qs(disk.device), model, human_size(disk.size))}}};
            }) | std::ranges::to<QVariantList>();
            m_loadingDisks = false;
            emit disksChanged();

            const auto current = m_config.device.value_or("");
            if (!m_disks.empty() && !std::ranges::contains(m_disks, current, &Disk::device)) {
                setDevice(qs(m_disks.front().device));
            } else {
                loadTable();
            } });
}

void PartitionEditor::setMode(Mode mode) {
    if (m_mode == mode || (!m_manualModesAllowed && (mode == Mode::Replace || mode == Mode::Manual))) {
        return;
    }
    m_mode = mode;
    resetEdits();
    rebuild();
}

void PartitionEditor::setDevice(const QString& device) {
    if (device == this->device()) {
        return;
    }
    m_config.device = device.isEmpty() ? std::nullopt : std::optional{device.toStdString()};
    resetEdits();
    loadTable();
}

void PartitionEditor::setFilesystem(const QString& filesystem) {
    if (m_filesystem != filesystem) {
        m_filesystem = filesystem;
        rebuild();
    }
}

void PartitionEditor::setEncrypt(bool encrypt) {
    if (m_encrypt != encrypt) {
        m_encrypt = encrypt;
        rebuild();
    }
}

void PartitionEditor::setPassphrase(const QString& passphrase) {
    if (m_passphrase != passphrase) {
        m_passphrase = passphrase;
        applyPassphrase();
        emit passphraseChanged();
        updateValid();
    }
}

void PartitionEditor::resetEdits() {
    m_target        = -1;
    m_shrinkPending = false;
    setKeep(0);
    m_edits.clear();
    m_created.clear();
    m_newTable.clear();
}

void PartitionEditor::setKeep(std::uint64_t bytes) {
    if (m_keep != bytes) {
        m_keep = bytes;
        emit keepBytesChanged();
    }
}

void PartitionEditor::loadTable() {
    const auto device = m_config.device.value_or("");
    const auto* disk  = gucc::utils::find_ptr(m_disks, device, &Disk::device);
    m_snapshot        = {
        .device        = device,
        .size_bytes    = disk != nullptr ? disk->size : 0,
        .table_type    = disk != nullptr ? disk->table_type : "",
        .partitions    = {},
        .shrink_limits = {},
    };
    m_shrinkBounds.clear();
    m_loadingTable = !device.empty();
    rebuild();
    if (device.empty()) {
        return;
    }

    run_async(this, [device] { return planner::list_partitions(device); }, [this, device](std::vector<planner::PartitionEntry> partitions) {
            if (m_snapshot.device != device) {
                return;
            }
            m_snapshot.partitions = std::move(partitions);
            m_loadingTable        = false;
            rebuild(); });
}

void PartitionEditor::requestShrinkBounds(uint number) {
    if (measure(number)) {
        emit planChanged();
    }
}

auto PartitionEditor::measure(std::uint32_t number) -> bool {
    const auto key   = QString::number(number);
    const auto* part = partition(number);
    if (part == nullptr || m_shrinkBounds.contains(key)) {
        return false;
    }
    m_shrinkBounds.insert(key, QVariantMap{{u"busy"_s, true}});

    run_async(this, [device = m_snapshot.device, number, fstype = part->fstype, size = part->size_bytes] { return planner::shrinkable_bounds(device, number, fstype, size); }, [this, device = m_snapshot.device, number, key](std::expected<std::pair<std::uint64_t, std::uint64_t>, std::string> bounds) {
            if (m_snapshot.device != device) {
                return;
            }
            if (bounds) {
                const auto [min, max] = *bounds;
                m_snapshot.shrink_limits.push_back({.number = number, .min_bytes = min});
                m_shrinkBounds.insert(key, QVariantMap{{u"min"_s, qulonglong{min}}, {u"max"_s, qulonglong{max}}});
                // first proposal: halfway between the minimum and the current size
                if (m_mode == Mode::Alongside && std::cmp_equal(m_target, number) && m_keep == 0) {
                    setKeep(std::midpoint(min, max) / kMiB * kMiB);
                }
            } else {
                m_shrinkBounds.insert(key, QVariantMap{{u"error"_s, qs(bounds.error())}});
            }
            rebuild(); });
    return true;
}

void PartitionEditor::setAlongside(uint number, qulonglong keepBytes) {
    auto keep = keepBytes / kMiB * kMiB;
    if (const auto bounds = m_shrinkBounds.value(QString::number(number)).toMap(); keep == 0 && bounds.contains(u"min"_s)) {
        keep = std::midpoint(bounds.value(u"min"_s).toULongLong(), bounds.value(u"max"_s).toULongLong()) / kMiB * kMiB;
    }
    if (std::cmp_equal(m_target, number) && keep == m_keep && !m_shrinkPending) {
        return;
    }
    m_target        = static_cast<int>(number);
    m_shrinkPending = false;
    setKeep(keep);
    std::ignore = measure(number);
    rebuild();
}

void PartitionEditor::previewShrink(qint64 keepBytes) {
    if (m_mode != Mode::Alongside || m_target < 0 || keepBytes <= 0) {
        return;
    }
    auto keep = static_cast<std::uint64_t>(keepBytes) / kMiB * kMiB;
    if (const auto bounds = m_shrinkBounds.value(QString::number(m_target)).toMap(); bounds.contains(u"min"_s)) {
        keep = std::clamp<std::uint64_t>(keep, bounds.value(u"min"_s).toULongLong(), bounds.value(u"max"_s).toULongLong());
    }
    if (keep != m_keep) {
        setKeep(keep);
        m_shrinkPending = true;
    }
}

void PartitionEditor::commitShrink() {
    if (std::exchange(m_shrinkPending, false)) {
        rebuild();
    }
}

void PartitionEditor::setReplace(uint number) {
    if (!std::cmp_equal(m_target, number)) {
        m_target = static_cast<int>(number);
        rebuild();
    }
}

void PartitionEditor::createPartition(qulonglong startBytes, qulonglong sizeBytes, const QString& fstype,
    const QString& mountpoint, const QString& label, bool boot, bool esp, const QString& luksPassphrase) {
    const auto size = sizeBytes / kMiB * kMiB;
    if (size == 0) {
        return;
    }
    std::vector<std::string_view> flags;
    if (boot) {
        flags.emplace_back("boot");
    }
    if (esp) {
        flags.emplace_back("esp");
    }
    m_created.push_back({
        .start           = startBytes,
        .end             = startBytes + size - 1,
        .fstype          = fstype.toStdString(),
        .label           = label.toStdString(),
        .mountpoint      = mountpoint.toStdString(),
        .flags           = gucc::utils::join(flags, ','),
        .luks_passphrase = luksPassphrase.toStdString(),
    });
    rebuild();
}

void PartitionEditor::removeCreated(int index) {
    if (index >= 0 && std::cmp_less(index, m_created.size())) {
        m_created.erase(m_created.begin() + index);
        rebuild();
    }
}

void PartitionEditor::editPartition(uint number, bool format, const QString& fstype, const QString& mountpoint,
    const QString& mountOpts, const QString& label, bool boot, bool esp, qulonglong resizeBytes) {
    const auto* part = partition(number);
    if (part == nullptr) {
        return;
    }
    const ExistingEdit edit{
        .format       = format,
        .fstype       = fstype.toStdString(),
        .mountpoint   = mountpoint.toStdString(),
        .mount_opts   = mountOpts.toStdString(),
        .label        = label.isEmpty() ? std::nullopt : std::optional{label.toStdString()},
        .boot         = boot != has_flag(part->flags, "boot") ? std::optional{boot} : std::nullopt,
        .esp          = esp != is_esp(*part) ? std::optional{esp} : std::nullopt,
        .resize_bytes = resizeBytes > 0 && resizeBytes < part->size_bytes ? resizeBytes / kMiB * kMiB : 0,
    };
    if (const auto found = m_edits.find(number); found != m_edits.end() && found->second == edit) {
        return;
    }
    m_edits[number] = edit;
    if (edit.resize_bytes > 0) {
        std::ignore = measure(number);
    }
    rebuild();
}

void PartitionEditor::deletePartition(uint number) {
    if (partition(number) != nullptr && !m_edits[number].deleted) {
        m_edits[number] = {.deleted = true};
        rebuild();
    }
}

void PartitionEditor::newTable(const QString& tableType) {
    auto table = tableType.toStdString();
    if (m_newTable == table && m_edits.empty() && m_created.empty()) {
        return;
    }
    m_edits.clear();
    m_created.clear();
    m_newTable = std::move(table);
    rebuild();
}

void PartitionEditor::revert() {
    if (m_target < 0 && m_keep == 0 && m_edits.empty() && m_created.empty() && m_newTable.empty()) {
        return;
    }
    resetEdits();
    rebuild();
}

auto PartitionEditor::partition(std::uint32_t number) const -> const planner::PartitionEntry* {
    return gucc::utils::find_ptr(m_snapshot.partitions, number, &planner::PartitionEntry::number);
}

// Alongside and Replace keep the disk's ESP, mounted where the bootloader wants it.
auto PartitionEditor::espMount() const -> std::optional<StagedMount> {
    if (!m_efi) {
        return std::nullopt;
    }
    const auto esp = std::ranges::find_if(m_snapshot.partitions, is_esp);
    if (esp == m_snapshot.partitions.end()) {
        return std::nullopt;
    }
    return StagedMount{
        .device     = esp->device,
        .mountpoint = std::string{cachyos::installer::bootloader_esp_layout(m_bootloader).mountpoint},
        .fstype     = esp->fstype,
        .is_esp     = true,
    };
}

auto PartitionEditor::rootMount(std::string device, bool format) const -> StagedMount {
    return {
        .device           = std::move(device),
        .mountpoint       = "/",
        .fstype           = m_filesystem.toStdString(),
        .format_requested = format || m_encrypt,
        .luks             = m_encrypt,
        // applyPassphrase fills in luks_passphrase
        .luks_mapper_name = m_encrypt ? mapper_name("/") : "",
    };
}

void PartitionEditor::buildAlongside(Plan& plan, QStringList& errors) const {
    const auto* part = m_target < 0 ? nullptr : partition(static_cast<std::uint32_t>(m_target));
    if (part == nullptr) {
        errors << u"Pick the partition to shrink."_s;
        return;
    }
    if (m_keep == 0) {
        const auto bounds = m_shrinkBounds.value(QString::number(part->number)).toMap();
        errors << (bounds.contains(u"error"_s) ? bounds.value(u"error"_s).toString() : u"Measuring how far %1 can shrink…"_s.arg(qs(part->device)));
        return;
    }

    const auto keep_end = part->start_bytes + m_keep - 1;
    plan.ops            = {
        {.kind = Kind::Resize, .number = part->number, .end_bytes = keep_end, .size_bytes = m_keep, .fstype = part->fstype},
        {.kind = Kind::Create, .start_bytes = keep_end + 1, .end_bytes = part->end_bytes, .fstype = m_encrypt ? "" : m_filesystem.toStdString()},
    };
    const auto created = replay(m_snapshot, plan.ops).created;
    plan.mounts.push_back(rootMount(created.empty() ? "" : created.front(), false));
}

void PartitionEditor::buildReplace(Plan& plan, QStringList& errors) const {
    const auto* part = m_target < 0 ? nullptr : partition(static_cast<std::uint32_t>(m_target));
    if (part == nullptr) {
        errors << u"Pick the partition to replace."_s;
        return;
    }
    plan.mounts.push_back(rootMount(part->device, true));
}

void PartitionEditor::buildManual(Plan& plan) const {
    if (!m_newTable.empty()) {
        plan.ops.push_back({.kind = Kind::NewTable, .table_type = m_newTable});
    } else {
        // deletes first: they free the numbers the creates take
        for (const auto& [number, edit] : m_edits) {
            if (edit.deleted) {
                plan.ops.push_back({.kind = Kind::Delete, .number = number});
            }
        }
        for (const auto& [number, edit] : m_edits) {
            const auto* part = partition(number);
            if (edit.deleted || part == nullptr) {
                continue;
            }
            if (edit.resize_bytes > 0) {
                plan.ops.push_back({.kind = Kind::Resize, .number = number, .end_bytes = part->start_bytes + edit.resize_bytes - 1, .size_bytes = edit.resize_bytes, .fstype = part->fstype});
            }
            for (const auto& [flag, state] : {std::pair{"boot"sv, edit.boot}, std::pair{"esp"sv, edit.esp}}) {
                if (state) {
                    plan.ops.push_back({.kind = Kind::SetFlag, .number = number, .flags = std::string{flag}, .flag_state = *state});
                }
            }
            if (edit.format) {
                plan.ops.push_back({.kind = Kind::Format, .number = number, .fstype = edit.fstype, .label = edit.label.value_or("")});
            } else if (edit.label) {
                plan.ops.push_back({.kind = Kind::SetLabel, .number = number, .fstype = part->fstype, .label = *edit.label});
            }
            if (!edit.mountpoint.empty()) {
                plan.mounts.push_back({
                    .device     = part->device,
                    .mountpoint = edit.mountpoint,
                    .fstype     = edit.format ? edit.fstype : part->fstype,
                    .mount_opts = edit.mount_opts,
                    .is_esp     = edit.esp.value_or(is_esp(*part)),
                });
            }
        }
    }

    // LUKS formats on the mapper, so its Create leaves the partition empty
    for (const auto& created : m_created) {
        const bool luks = !created.luks_passphrase.empty();
        plan.ops.push_back({.kind = Kind::Create, .start_bytes = created.start, .end_bytes = created.end, .fstype = luks ? "" : created.fstype, .label = luks ? "" : created.label, .flags = created.flags});
    }
    const auto devices = replay(m_snapshot, plan.ops).created;
    for (const auto& [created, device] : std::ranges::views::zip(m_created, devices)) {
        if (created.mountpoint.empty()) {
            continue;
        }
        const bool luks = !created.luks_passphrase.empty();
        plan.mounts.push_back({
            .device           = device,
            .mountpoint       = created.mountpoint,
            .fstype           = created.fstype,
            .format_requested = luks,
            .is_esp           = has_flag(created.flags, "esp"),
            .luks             = luks,
            .luks_passphrase  = created.luks_passphrase,
            .luks_mapper_name = luks ? mapper_name(created.mountpoint) : "",
        });
    }
}

void PartitionEditor::rebuild() {
    Plan plan;
    QStringList errors;
    const auto device = m_config.device.value_or("");
    if (device.empty()) {
        errors << u"Pick a target disk."_s;
    }

    switch (m_mode) {
    case Mode::Erase:
        break;
    case Mode::Alongside:
        buildAlongside(plan, errors);
        break;
    case Mode::Replace:
        buildReplace(plan, errors);
        break;
    case Mode::Manual:
        buildManual(plan);
        break;
    }
    if (m_mode == Mode::Alongside || m_mode == Mode::Replace) {
        if (auto esp = espMount()) {
            plan.mounts.push_back(*std::move(esp));
        }
    }

    m_config.allow_auto_partition = m_mode == Mode::Erase;
    if (m_mode == Mode::Erase) {
        m_config.partition_edits.reset();
        m_config.fs_name = m_filesystem.isEmpty() ? std::nullopt : std::optional{m_filesystem.toStdString()};
        // Calamares' grub override sets allowZfsEncryption: false
        if (m_encrypt && m_filesystem == u"zfs"_s && m_bootloader == gucc::bootloader::BootloaderType::Grub) {
            errors << u"GRUB cannot unlock an encrypted ZFS root; pick another bootloader."_s;
        }
    } else {
        const auto* root         = gucc::utils::find_ptr(plan.mounts, "/"sv, &StagedMount::mountpoint);
        m_config.fs_name         = root != nullptr && !root->fstype.empty() ? std::optional{root->fstype} : std::nullopt;
        m_config.partition_edits = cachyos::installer::PartitionEditsConfig{.ops = plan.ops, .mounts = plan.mounts};

        if (m_loadingTable) {
            errors << u"Reading the partition table of %1…"_s.arg(qs(device));
        } else if (!device.empty() && errors.isEmpty()) {
            // valid() checks the passphrase, so typing it never re-plans
            auto mounts = plan.mounts;
            for (auto& mount : mounts | std::ranges::views::filter([](const StagedMount& entry) { return entry.luks && entry.luks_passphrase.empty(); })) {
                mount.luks_passphrase = "-";
            }
            if (auto valid = planner::validate_partition_plan(m_snapshot, plan.ops, mounts, m_efi); !valid) {
                for (const auto& error : valid.error()) {
                    errors << qs(error);
                }
            }
        }
    }
    m_errors = std::move(errors);

    const auto result = replay(m_snapshot, plan.ops);
    m_partitionRows   = m_snapshot.partitions | std::ranges::views::transform([this](const planner::PartitionEntry& part) {
        const auto found = m_edits.find(part.number);
        const auto edit  = found != m_edits.end() ? found->second : ExistingEdit{};
        QStringList pending;
        if (!m_newTable.empty()) {
            pending << u"wiped"_s;
        } else if (edit.deleted) {
            pending << u"delete"_s;
        } else {
            if (edit.resize_bytes > 0) {
                pending << u"shrink to "_s + human_size(edit.resize_bytes);
            }
            if (edit.format) {
                pending << u"format "_s + qs(edit.fstype);
            }
            if (!edit.mountpoint.empty()) {
                pending << u"mount "_s + qs(edit.mountpoint);
            }
        }
        return QVariant{QVariantMap{
            {u"number"_s, part.number},
            {u"device"_s, qs(part.device)},
            {u"startBytes"_s, qulonglong{part.start_bytes}},
            {u"sizeBytes"_s, qulonglong{part.size_bytes}},
            {u"usedBytes"_s, qulonglong{part.used_bytes}},
            {u"fstype"_s, qs(part.fstype)},
            {u"label"_s, qs(part.label)},
            {u"partType"_s, qs(part.part_type)},
            {u"mounted"_s, !part.mountpoints.empty()},
            {u"shrinkable"_s, is_shrinkable(part.fstype) && part.mountpoints.empty()},
            {u"boot"_s, edit.boot.value_or(has_flag(part.flags, "boot"))},
            {u"esp"_s, edit.esp.value_or(is_esp(part))},
            {u"format"_s, edit.format},
            {u"newFstype"_s, edit.format ? qs(edit.fstype) : qs(part.fstype)},
            {u"mountpoint"_s, qs(edit.mountpoint)},
            {u"mountOpts"_s, qs(edit.mount_opts)},
            {u"newLabel"_s, qs(edit.label.value_or(""))},
            {u"resizeBytes"_s, qulonglong{edit.resize_bytes}},
            {u"pending"_s, pending.join(u", "_s)},
        }};
    }) | std::ranges::to<QVariantList>();
    m_layoutRows      = result.table | std::ranges::views::transform([](const Segment& segment) {
        return QVariant{QVariantMap{
            {u"number"_s, segment.number},
            {u"device"_s, qs(segment.device)},
            {u"startBytes"_s, qulonglong{segment.start}},
            {u"sizeBytes"_s, qulonglong{segment.end - segment.start + 1}},
            {u"usedBytes"_s, qulonglong{segment.used}},
            {u"fstype"_s, qs(segment.fstype)},
            {u"label"_s, qs(segment.label)},
            {u"created"_s, segment.created},
        }};
    }) | std::ranges::to<QVariantList>();
    m_freeRows        = result.free | std::ranges::views::transform([](const planner::FreeSpaceRegion& region) {
        return QVariant{QVariantMap{
            {u"startBytes"_s, qulonglong{region.start_bytes}},
            {u"sizeBytes"_s, qulonglong{region.size_bytes}},
        }};
    }) | std::ranges::to<QVariantList>();
    m_createdRows     = m_created | std::ranges::views::enumerate | std::ranges::views::transform([&result](const auto& entry) {
        const auto& [index, created] = entry;
        const auto i                 = static_cast<std::size_t>(index);
        return QVariant{QVariantMap{
            {u"device"_s, i < result.created.size() ? qs(result.created[i]) : QString{}},
            {u"sizeBytes"_s, qulonglong{created.end - created.start + 1}},
            {u"fstype"_s, qs(created.fstype)},
            {u"mountpoint"_s, qs(created.mountpoint)},
            {u"flags"_s, qs(created.flags)},
            {u"luks"_s, !created.luks_passphrase.empty()},
        }};
    }) | std::ranges::to<QVariantList>();

    if (m_mode == Mode::Erase) {
        m_summary = {u"Erase %1 and install on %2%3"_s.arg(qs(device), m_filesystem, m_encrypt ? u" (encrypted)"_s : QString{})};
        if (m_efi) {
            const auto esp = cachyos::installer::bootloader_esp_layout(m_bootloader);
            m_summary << u"%1 EFI system partition at %2"_s.arg(QString::fromUtf8(esp.size), QString::fromUtf8(esp.mountpoint));
        }
    } else {
        m_summary.clear();
        for (const auto& op : plan.ops) {
            m_summary << describe(op, device);
        }
        for (const auto& mount : plan.mounts) {
            m_summary << describe(mount);
        }
    }
    applyPassphrase();
    emit planChanged();
    updateValid();
}

void PartitionEditor::applyPassphrase() {
    const auto passphrase    = m_encrypt ? std::optional{m_passphrase.toStdString()} : std::nullopt;
    const bool zfs           = m_filesystem == u"zfs"_s;
    const bool erase         = m_mode == Mode::Erase;
    m_config.luks_passphrase = erase && !zfs ? passphrase : std::nullopt;
    m_config.zfs_passphrase  = erase && zfs ? passphrase : std::nullopt;
    // Manual LUKS mounts carry their own passphrase
    if (m_config.partition_edits && (m_mode == Mode::Alongside || m_mode == Mode::Replace)) {
        if (auto* root = gucc::utils::find_ptr(m_config.partition_edits->mounts, "/"sv, &StagedMount::mountpoint); root != nullptr && root->luks) {
            root->luks_passphrase = passphrase.value_or("");
        }
    }
}

void PartitionEditor::updateValid() {
    const bool needs_passphrase = m_encrypt && m_mode != Mode::Manual && m_passphrase.isEmpty();
    if (const bool valid = m_errors.isEmpty() && !needs_passphrase; m_valid != valid) {
        m_valid = valid;
        emit validChanged();
    }
}
