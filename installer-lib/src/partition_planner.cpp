#include "cachyos/partition_planner.hpp"
#include "cachyos/disk.hpp"
#include "detail/result.hpp"

// import gucc
#include "gucc/block_devices.hpp"
#include "gucc/btrfs_query.hpp"
#include "gucc/io_utils.hpp"
#include "gucc/luks.hpp"
#include "gucc/lvm.hpp"
#include "gucc/mount_partitions.hpp"
#include "gucc/partition_config.hpp"
#include "gucc/partitioning.hpp"
#include "gucc/ranges_utils.hpp"
#include "gucc/string_utils.hpp"
#include "gucc/system_query.hpp"
#include "gucc/zfs_query.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <random>
#include <ranges>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <fmt/compile.h>
#include <fmt/format.h>
#include <fmt/ranges.h>

#include <spdlog/spdlog.h>

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

// NOLINTNEXTLINE
using namespace cachyos::installer::partition_planner;

auto block_devices_inventory() noexcept -> std::vector<DeviceEntry> {
    auto devs = gucc::disk::list_block_devices();
    if (!devs) {
        return {};
    }

    return std::move(*devs)
        | std::ranges::views::as_rvalue
        | std::ranges::views::transform([](gucc::disk::BlockDevice dev) {
              // TODO(vnepogodin): can be just std::vector<DeviceEntry>
              return DeviceEntry{
                  .name        = std::move(dev.name),
                  .type        = std::move(dev.type),
                  .fstype      = std::move(dev.fstype),
                  .label       = std::move(dev.label).value_or(""),
                  .model       = std::move(dev.model).value_or(""),
                  .size_bytes  = dev.size.value_or(0),
                  .parent      = std::move(dev.pkname).value_or(""),
                  .mountpoints = std::move(dev.mountpoints),
                  .uuid        = std::move(dev.uuid),
                  .partuuid    = std::move(dev.partuuid).value_or(""),
              };
          })
        | std::ranges::to<std::vector<DeviceEntry>>();
}

auto btrfs_subvolumes_inventory(const std::vector<DeviceEntry>& devices) noexcept
    -> std::vector<ExistingBtrfsSubvolume> {
    std::vector<ExistingBtrfsSubvolume> out;
    for (const auto& dev : devices | std::ranges::views::filter([](const DeviceEntry& entry) { return entry.fstype == "btrfs"sv; })) {
        for (const auto& mountpoint : dev.mountpoints) {
            out.append_range(gucc::fs::list_btrfs_subvolumes(mountpoint, ""sv)
                | std::ranges::views::as_rvalue
                | std::ranges::views::transform([&dev](gucc::fs::BtrfsSubvolume subvol) {
                      return ExistingBtrfsSubvolume{.device = dev.name, .subvolume = std::move(subvol.subvolume)};
                  }));
        }
    }
    return out;
}

auto zfs_pools_inventory() noexcept -> std::vector<ExistingZfsPool> {
    return gucc::fs::list_zfs_pools()
        | std::ranges::views::as_rvalue
        | std::ranges::views::transform([](gucc::fs::ZfsPoolInfo pool) { return ExistingZfsPool{.name = std::move(pool.name)}; })
        | std::ranges::to<std::vector<ExistingZfsPool>>();
}

auto lvm_groups_inventory() noexcept -> std::vector<ExistingLvmGroup> {
    return gucc::lvm::show_volume_groups()
        | std::ranges::views::as_rvalue
        | std::ranges::views::transform([](std::pair<std::string, std::string> group) {
              return ExistingLvmGroup{.name = std::move(group.first), .size = std::move(group.second)};
          })
        | std::ranges::to<std::vector<ExistingLvmGroup>>();
}

[[nodiscard]] auto validate_luks_inputs(std::string_view device,
    std::string_view mapper_name,
    std::string_view passphrase) noexcept
    -> std::expected<void, std::string> {
    if (device.empty()) {
        return std::unexpected(std::string{"device is empty"});
    }
    if (mapper_name.empty()) {
        return std::unexpected(std::string{"mapper_name is empty"});
    }
    if (passphrase.empty()) {
        return std::unexpected(std::string{"passphrase is empty"});
    }
    return {};
}

auto open_luks(LuksVersion version, std::string_view passphrase, std::string_view device, std::string_view mapper_name) noexcept
    -> std::expected<void, std::string> {
    return cachyos::installer::lift(gucc::crypto::luks_open(version, passphrase, device, mapper_name),
        fmt::format(FMT_COMPILE("failed to open LUKS partition {} as {}"), device, mapper_name));
}

// lsblk START unit, whatever the physical sector size
constexpr std::uint64_t kSectorBytes{512};
// MBR/GPT headers and alignment slack at either end of a disk
constexpr std::uint64_t kEdgeReserveBytes{1024ULL * 1024ULL};
// smaller gaps are alignment slack
constexpr std::uint64_t kMinFreeBytes{1024ULL * 1024ULL};
// shrink headroom floor, so the filesystem keeps room to work in
constexpr std::uint64_t kMinShrinkHeadroomBytes{1024ULL * 1024ULL * 1024ULL};
// msdos without extended partitions
constexpr std::uint32_t kMaxMsdosPartitions{4};

auto to_partition_entry(gucc::disk::BlockDevice dev) -> PartitionEntry {
    const auto start = dev.start.value_or(0) * kSectorBytes;
    const auto size  = dev.size.value_or(0);
    auto part_type   = std::move(dev.parttypename).value_or("");
    return PartitionEntry{
        .number      = gucc::disk::parse_partition_number(dev.name),
        .start_bytes = start,
        .end_bytes   = size > 0 ? start + size - 1 : start,
        .size_bytes  = size,
        .device      = std::move(dev.name),
        .fstype      = std::move(dev.fstype),
        // the flags the Manual editor recognizes
        .flags       = part_type == "EFI System"sv ? "boot, esp" : "",
        .part_type   = std::move(part_type),
        .label       = std::move(dev.label).value_or(""),
        .used_bytes  = dev.fsused.value_or(0),
        .mountpoints = std::move(dev.mountpoints),
    };
}

auto lift_void(gucc::Result<void> res) -> std::expected<void, std::string> {
    return cachyos::installer::lift(std::move(res));
}

auto apply_partition_op(std::string_view device, const PartitionOp& op, std::string& last_created) -> std::expected<void, std::string> {
    using Kind      = PartitionOp::Kind;
    const auto part = gucc::disk::insert_partition_number(device, op.number);
    switch (op.kind) {
    case Kind::NewTable:
        return lift_void(gucc::disk::create_partition_table(device, op.table_type));
    case Kind::Delete:
        return lift_void(gucc::disk::delete_partition(device, op.number));
    case Kind::Resize:
        return lift_void(gucc::disk::shrink_partition(device, op.number, op.fstype, op.size_bytes, op.end_bytes));
    case Kind::Format:
        if (auto res = lift_void(gucc::fs::format_partition(part, gucc::fs::string_to_filesystem_type(op.fstype))); !res || op.label.empty()) {
            return res;
        }
        return lift_void(gucc::disk::set_filesystem_label(part, op.fstype, op.label));
    case Kind::SetFlag:
        return lift_void(gucc::disk::set_partition_flag(device, op.number, op.flags, op.flag_state));
    case Kind::SetLabel:
        return lift_void(gucc::disk::set_filesystem_label(part, op.fstype, op.label));
    case Kind::Create:
        break;
    }

    auto created = cachyos::installer::lift(gucc::disk::create_partition(device, op.start_bytes, op.end_bytes));
    if (!created) {
        return std::unexpected(std::move(created).error());
    }
    last_created = *std::move(created);
    if (!op.fstype.empty()) {
        if (auto res = lift_void(gucc::fs::format_partition(last_created, gucc::fs::string_to_filesystem_type(op.fstype))); !res) {
            return res;
        }
        if (!op.label.empty()) {
            if (auto res = lift_void(gucc::disk::set_filesystem_label(last_created, op.fstype, op.label)); !res) {
                return res;
            }
        }
    }
    const auto number = gucc::disk::parse_partition_number(last_created);
    for (const auto flag : gucc::utils::make_split_view(op.flags, ',')) {
        const auto name = gucc::utils::trim(flag);
        if (name.empty()) {
            continue;
        }
        if (auto res = lift_void(gucc::disk::set_partition_flag(device, number, name, true)); !res) {
            return res;
        }
    }
    return {};
}

auto shrink_floor(std::string_view partition, std::string_view fstype) -> std::expected<std::uint64_t, std::string> {
    return cachyos::installer::lift(gucc::disk::filesystem_min_bytes(partition, fstype)).transform([](std::uint64_t min) {
        return min + std::max(kMinShrinkHeadroomBytes, min / 10);
    });
}

constexpr auto is_shrinkable(std::string_view fstype) noexcept -> bool {
    return fstype == "ext4"sv || fstype == "ntfs"sv;
}

auto is_formattable(std::string_view fstype) noexcept -> bool {
    return !gucc::fs::get_mkfs_command(gucc::fs::string_to_filesystem_type(fstype)).empty();
}

// the filesystems gucc::disk::set_filesystem_label has a tool for
constexpr auto is_labelable(std::string_view fstype) noexcept -> bool {
    return std::ranges::contains(std::array{"ext4"sv, "btrfs"sv, "xfs"sv, "vfat"sv, "ntfs"sv}, fstype);
}

constexpr auto op_name(PartitionOp::Kind kind) noexcept -> std::string_view {
    using Kind = PartitionOp::Kind;
    switch (kind) {
    case Kind::Create:
        return "create"sv;
    case Kind::Delete:
        return "delete"sv;
    case Kind::Resize:
        return "resize"sv;
    case Kind::Format:
        return "format"sv;
    case Kind::SetFlag:
        return "set_flag"sv;
    case Kind::SetLabel:
        return "set_label"sv;
    case Kind::NewTable:
        return "new_table"sv;
    }
    return "unknown"sv;
}

// parted gives a new partition the lowest unused number
auto next_free_number(const std::vector<PartitionEntry>& table) -> std::uint32_t {
    std::uint32_t number{1};
    while (std::ranges::contains(table, number, &PartitionEntry::number)) {
        ++number;
    }
    return number;
}

// the table once the ops ran, and the numbers the Create ops get
struct Replay final {
    std::vector<PartitionEntry> table;
    std::vector<std::uint32_t> created;
};

auto replay_ops(const DiskSnapshot& disk, const std::vector<PartitionOp>& ops, std::vector<std::string>& errors) -> Replay {
    using Kind = PartitionOp::Kind;
    Replay replay{.table = disk.partitions, .created = {}};
    std::ranges::sort(replay.table, {}, &PartitionEntry::start_bytes);
    auto table_type = disk.table_type;

    for (const auto& [index, op] : ops | std::ranges::views::enumerate) {
        const auto report = [&errors, index, &op]<class... Args>(fmt::format_string<Args...> format, Args&&... args) {
            errors.push_back(fmt::format(FMT_COMPILE("op {} ({}): {}"), index + 1, op_name(op.kind), fmt::format(format, std::forward<Args>(args)...)));
        };

        if (op.kind == Kind::NewTable) {
            if (op.table_type != "gpt"sv && op.table_type != "msdos"sv) {
                report("table type must be 'gpt' or 'msdos', got '{}'", op.table_type);
            }
            for (const auto& part : replay.table | std::ranges::views::filter([](const PartitionEntry& entry) { return !entry.mountpoints.empty(); })) {
                report("{} is mounted at {}", part.device, fmt::join(part.mountpoints, ", "));
            }
            replay.table.clear();
            table_type = op.table_type;
            continue;
        }
        if (op.kind == Kind::Create) {
            if (table_type.empty()) {
                report("{} has no partition table, add a new_table op first", disk.device);
            }
            if (op.end_bytes <= op.start_bytes) {
                report("empty range [{}, {}]", op.start_bytes, op.end_bytes);
                continue;
            }
            const auto regions = free_regions(disk.size_bytes, replay.table);
            const auto inside  = [&op](const FreeSpaceRegion& gap) { return op.start_bytes >= gap.start_bytes && op.end_bytes <= gap.end_bytes; };
            if (!std::ranges::any_of(regions, inside)) {
                report("[{}, {}] is not inside free space", op.start_bytes, op.end_bytes);
            }
            if (!op.fstype.empty() && !is_formattable(op.fstype)) {
                report("cannot format as '{}'", op.fstype);
            }
            if (!op.label.empty() && !is_labelable(op.fstype)) {
                report("cannot label '{}'", op.fstype);
            }
            const auto number = next_free_number(replay.table);
            if ((table_type == "msdos"sv || table_type == "dos"sv) && number > kMaxMsdosPartitions) {
                report("an msdos table holds {} primary partitions", kMaxMsdosPartitions);
            }
            replay.table.push_back({.number = number, .start_bytes = op.start_bytes, .end_bytes = op.end_bytes, .size_bytes = op.end_bytes - op.start_bytes + 1, .device = gucc::disk::insert_partition_number(disk.device, number), .fstype = op.fstype});
            std::ranges::sort(replay.table, {}, &PartitionEntry::start_bytes);
            replay.created.push_back(number);
            continue;
        }

        auto* part = gucc::utils::find_ptr(replay.table, op.number, &PartitionEntry::number);
        if (part == nullptr) {
            report("partition {} does not exist at this point", op.number);
            continue;
        }
        const bool destructive = op.kind == Kind::Delete || op.kind == Kind::Resize || op.kind == Kind::Format;
        if (destructive && !part->mountpoints.empty()) {
            report("{} is mounted at {}", part->device, fmt::join(part->mountpoints, ", "));
        }

        switch (op.kind) {
        case Kind::Delete:
            std::erase_if(replay.table, [number = op.number](const PartitionEntry& entry) { return entry.number == number; });
            break;
        case Kind::Resize: {
            if (std::ranges::contains(replay.created, op.number)) {
                report("partition {} is created by this plan, size it there", op.number);
                break;
            }
            if (!is_shrinkable(op.fstype)) {
                report("only ext4 and ntfs can be shrunk, got '{}'", op.fstype);
            } else if (!part->fstype.empty() && part->fstype != op.fstype) {
                report("partition {} holds '{}', not '{}'", op.number, part->fstype, op.fstype);
            }
            if (op.end_bytes <= part->start_bytes || op.end_bytes >= part->end_bytes) {
                report("new end {} must lie inside partition {} [{}, {}]; resize only shrinks", op.end_bytes, op.number, part->start_bytes, part->end_bytes);
                break;
            }
            const auto new_size = op.end_bytes - part->start_bytes + 1;
            if (op.size_bytes == 0 || op.size_bytes > new_size) {
                report("filesystem size {} does not fit the {} byte partition", op.size_bytes, new_size);
            }
            const auto* limit = gucc::utils::find_ptr(disk.shrink_limits, op.number, &ShrinkLimit::number);
            if (limit == nullptr) {
                report("minimum size of partition {} is unknown", op.number);
            } else if (op.size_bytes < limit->min_bytes) {
                report("filesystem size {} is below the {} byte minimum of partition {}", op.size_bytes, limit->min_bytes, op.number);
            }
            part->end_bytes  = op.end_bytes;
            part->size_bytes = new_size;
            break;
        }
        case Kind::Format:
            if (!is_formattable(op.fstype)) {
                report("cannot format as '{}'", op.fstype);
            }
            if (!op.label.empty() && !is_labelable(op.fstype)) {
                report("cannot label '{}'", op.fstype);
            }
            part->fstype = op.fstype;
            break;
        case Kind::SetFlag:
            if (op.flags.empty() || gucc::utils::contains(op.flags, ","sv)) {
                report("needs exactly one flag, got '{}'", op.flags);
            }
            break;
        case Kind::SetLabel:
            if (op.label.empty()) {
                report("label is empty");
            }
            if (!is_labelable(op.fstype)) {
                report("cannot label '{}'", op.fstype);
            }
            break;
        case Kind::Create:
        case Kind::NewTable:
            break;
        }
    }
    return replay;
}

void check_mounts(const DiskSnapshot& disk, const Replay& replay, const std::vector<PartitionOp>& ops,
    const std::vector<StagedMount>& mounts, bool is_efi, std::vector<std::string>& errors) {
    const auto last_create = std::ranges::find_last(ops, PartitionOp::Kind::Create, &PartitionOp::kind);

    // what each row claims, empty when unresolved
    struct Claim final {
        std::string device;
        std::string mountpoint;
        std::string mapper;
    };
    std::vector<Claim> resolved;
    resolved.reserve(mounts.size());
    for (const auto& mount : mounts) {
        const auto mountpoint = mount.is_esp && mount.mountpoint.empty() ? "/boot/efi"s : mount.mountpoint;
        const auto report     = [&errors, &mountpoint]<class... Args>(fmt::format_string<Args...> format, Args&&... args) {
            errors.push_back(fmt::format(FMT_COMPILE("mount '{}': {}"), mountpoint, fmt::format(format, std::forward<Args>(args)...)));
        };

        std::string device;
        if (mount.created) {
            if (replay.created.empty()) {
                report("no create op makes the partition it uses");
            } else {
                device = gucc::disk::insert_partition_number(disk.device, replay.created.back());
            }
        } else if (mount.device.empty()) {
            report("device is empty");
        } else {
            device = mount.device;
        }

        // only partitions of this disk can be checked against the replay
        const auto number = gucc::disk::parse_partition_number(device);
        if (!device.empty() && number != 0 && gucc::disk::insert_partition_number(disk.device, number) == device) {
            const auto* part = gucc::utils::find_ptr(replay.table, number, &PartitionEntry::number);
            if (part == nullptr) {
                report("{} does not exist once the ops ran", device);
            } else if (mount.format_requested && !part->mountpoints.empty()) {
                report("{} is mounted at {}", device, fmt::join(part->mountpoints, ", "));
            }
        }

        if (!mountpoint.starts_with('/')) {
            report("mountpoint must be an absolute path");
        }
        if (mount.fstype == "zfs"sv) {
            report("zfs pools are not set up by partition edits");
        } else if (mount.format_requested && !mount.is_esp && !is_formattable(mount.fstype)) {
            report("cannot format as '{}'", mount.fstype);
        }
        if (mountpoint == "/"sv && mount.fstype.empty()) {
            report("the root filesystem type is empty");
        }

        if (mount.luks) {
            if (mount.luks_passphrase.empty()) {
                report("LUKS passphrase is empty");
            }
            if (mount.luks_mapper_name.empty()) {
                report("LUKS mapper name is empty");
            }
            if (!mount.format_requested) {
                report("LUKS wipes the partition, so the mount must request a format");
            }
            if (mount.created && last_create.begin() != ops.end() && !last_create.begin()->fstype.empty()) {
                report("the create op of a LUKS partition must leave the filesystem empty");
            }
        }
        resolved.push_back({.device = std::move(device), .mountpoint = mountpoint, .mapper = mount.luks ? mount.luks_mapper_name : ""s});
    }

    // report the later row of each duplicate
    for (const auto& [index, row] : resolved | std::ranges::views::enumerate) {
        const auto earlier = resolved | std::ranges::views::take(index);
        if (!row.device.empty() && std::ranges::contains(earlier, row.device, &Claim::device)) {
            errors.push_back(fmt::format(FMT_COMPILE("{} is mounted more than once"), row.device));
        }
        if (std::ranges::contains(earlier, row.mountpoint, &Claim::mountpoint)) {
            errors.push_back(fmt::format(FMT_COMPILE("mountpoint '{}' is used more than once"), row.mountpoint));
        }
        if (!row.mapper.empty() && std::ranges::contains(earlier, row.mapper, &Claim::mapper)) {
            errors.push_back(fmt::format(FMT_COMPILE("LUKS mapper '{}' is used more than once"), row.mapper));
        }
    }

    if (!std::ranges::contains(resolved, "/"sv, &Claim::mountpoint)) {
        errors.emplace_back("no partition is mounted at '/'");
    }
    if (is_efi && !std::ranges::contains(mounts, true, &StagedMount::is_esp)) {
        errors.emplace_back("a UEFI install needs a mount marked as the EFI system partition");
    }
}

auto check_plan(const DiskSnapshot& disk, const std::vector<PartitionOp>& ops, const std::vector<StagedMount>& mounts,
    bool is_efi, std::vector<std::string>& errors) -> Replay {
    auto replay = replay_ops(disk, ops, errors);
    check_mounts(disk, replay, ops, mounts, is_efi, errors);
    return replay;
}

// the disk as the plan sees it, probing the shrink floor of each partition a Resize names
auto snapshot_disk(std::string_view device, const std::vector<PartitionOp>& ops, std::vector<std::string>& errors) -> DiskSnapshot {
    const auto disk = gucc::disk::query_block_device(device);
    if (!disk || !disk->size) {
        errors.push_back(fmt::format(FMT_COMPILE("cannot read the size of {}"), device));
    }
    DiskSnapshot snapshot{
        .device        = std::string{device},
        .size_bytes    = disk ? disk->size.value_or(0) : 0,
        .table_type    = disk ? disk->pttype.value_or("") : "",
        .partitions    = list_partitions(device),
        .shrink_limits = {},
    };
    for (const auto& op : ops | std::ranges::views::filter([](const PartitionOp& entry) { return entry.kind == PartitionOp::Kind::Resize; })) {
        const auto* part = gucc::utils::find_ptr(snapshot.partitions, op.number, &PartitionEntry::number);
        // the replay reports the rest
        if (part == nullptr || !part->mountpoints.empty() || !is_shrinkable(op.fstype)
            || std::ranges::contains(snapshot.shrink_limits, op.number, &ShrinkLimit::number)) {
            continue;
        }
        if (auto floor = shrink_floor(part->device, op.fstype)) {
            snapshot.shrink_limits.push_back({.number = op.number, .min_bytes = *floor});
        } else {
            errors.push_back(fmt::format(FMT_COMPILE("partition {}: {}"), op.number, floor.error()));
        }
    }
    return snapshot;
}

}  // namespace

namespace cachyos::installer::partition_planner {

auto discover() noexcept -> DiskInventory {
    DiskInventory inv{};
    inv.block_devices    = block_devices_inventory();
    inv.btrfs_subvolumes = btrfs_subvolumes_inventory(inv.block_devices);
    inv.zfs_pools        = zfs_pools_inventory();
    inv.lvm_groups       = lvm_groups_inventory();
    return inv;
}

auto default_btrfs_layout() noexcept -> std::vector<BtrfsSubvolumeChoice> {
    return convert_subvolumes<BtrfsSubvolumeChoice>(cachyos::installer::default_btrfs_subvolumes());
}

auto suggest_mountpoint_for_subvolume(std::string_view subvol_path) noexcept -> std::string {
    const auto name = gucc::utils::strip_prefix(subvol_path, "/"sv).value_or(subvol_path);
    if (name.empty()) {
        return {};
    }

    static constexpr std::array<std::pair<std::string_view, std::string_view>, 8> kKnown{{
        {"@"sv, "/"sv},
        {"@home"sv, "/home"sv},
        {"@root"sv, "/root"sv},
        {"@srv"sv, "/srv"sv},
        {"@cache"sv, "/var/cache"sv},
        {"@tmp"sv, "/var/tmp"sv},
        {"@log"sv, "/var/log"sv},
        {"@snapshots"sv, "/.snapshots"sv},
    }};
    for (const auto& [subvolname, subvolpath] : kKnown) {
        if (name == subvolname) {
            return std::string{subvolpath};
        }
    }

    // Unknown subvolume. /@
    const auto stem = gucc::utils::strip_prefix(name, "@"sv).value_or(name);
    std::string out{"/"};
    out.append(stem);
    return out;
}

auto inspect_existing_btrfs(std::string_view device) noexcept
    -> std::expected<std::vector<std::string>, std::string> {
    if (device.empty()) {
        return std::unexpected(std::string{"device is empty"});
    }

    namespace fs = std::filesystem;
    std::error_code ec;
    const auto scratch = fs::temp_directory_path() / fmt::format("cachyos-btrfs-inspect-{}", std::random_device{}());

    fs::create_directories(scratch, ec);
    if (ec) {
        return std::unexpected(fmt::format("failed to create scratch dir: {}", ec.message()));
    }

    std::vector<gucc::fs::BtrfsSubvolume> subvols;
    {
        // discovery only, never modify the source FS
        auto mount = gucc::mount::ScopedMount::mount(device, scratch.string(), "ro"sv, "btrfs"sv);
        if (!mount) {
            fs::remove_all(scratch, ec);
            return std::unexpected(fmt::format(FMT_COMPILE("failed to mount {} for inspection: {}"), device, mount.error().context));
        }
        subvols = gucc::fs::list_btrfs_subvolumes(scratch.string(), ""sv);
    }
    fs::remove_all(scratch, ec);

    return std::move(subvols)
        | std::ranges::views::as_rvalue
        | std::ranges::views::transform(&gucc::fs::BtrfsSubvolume::subvolume)
        | std::ranges::to<std::vector<std::string>>();
}

auto default_zfs_layout(std::string_view zpool_name) noexcept
    -> std::vector<ZfsDatasetChoice> {
    return cachyos::installer::default_zfs_datasets(zpool_name)
        | std::ranges::views::as_rvalue
        | std::ranges::views::transform([](gucc::fs::ZfsDataset dataset) {
              return ZfsDatasetChoice{.dataset = std::move(dataset.zpath), .mountpoint = std::move(dataset.mountpoint)};
          })
        | std::ranges::to<std::vector<ZfsDatasetChoice>>();
}

auto prepare_default_zpool(std::string_view partition,
    std::string_view zpool_name,
    std::string_view mountpoint) noexcept
    -> std::expected<void, std::string> {
    return cachyos::installer::zfs_auto_pres(partition, zpool_name, mountpoint).transform([](auto&&) { });
}

auto encrypt_partition(const LuksFormatRequest& req) noexcept
    -> std::expected<void, std::string> {
    if (auto v = validate_luks_inputs(req.device, req.mapper_name, req.passphrase); !v) {
        return v;
    }
    if (auto res = lift(gucc::crypto::luks_format(req.version, req.passphrase, req.device, req.extra_flags),
            fmt::format(FMT_COMPILE("failed to format LUKS partition {}"), req.device));
        !res) {
        return res;
    }
    return open_luks(req.version, req.passphrase, req.device, req.mapper_name);
}

auto open_encrypted_partition(const LuksOpenRequest& req) noexcept
    -> std::expected<void, std::string> {
    if (auto v = validate_luks_inputs(req.device, req.mapper_name, req.passphrase); !v) {
        return v;
    }
    return open_luks(req.version, req.passphrase, req.device, req.mapper_name);
}

auto finalize_plan(PartitionPlan plan) noexcept
    -> std::expected<MountSelections, std::string> {
    if (plan.root.device.empty()) {
        return std::unexpected(std::string{"root device is empty"});
    }
    if (plan.root.fstype.empty()) {
        return std::unexpected(std::string{"root fstype is empty"});
    }
    if (plan.swap.type == SwapSelection::Type::Partition && plan.swap.device.empty()) {
        return std::unexpected(std::string{"swap partition selected, but device is empty"});
    }

    MountSelections out;
    out.root       = std::move(plan.root);
    out.swap       = std::move(plan.swap);
    out.esp        = std::move(plan.esp);
    out.additional = std::move(plan.additional);

    out.btrfs_subvolumes = convert_subvolumes<gucc::fs::BtrfsSubvolume>(std::move(plan.btrfs_subvolumes));
    return out;
}

auto list_partitions(std::string_view device) noexcept -> std::vector<PartitionEntry> {
    auto devices = gucc::disk::list_block_devices();
    if (!devices) {
        return {};
    }
    auto partitions = *std::move(devices)
        | std::ranges::views::as_rvalue
        | std::ranges::views::filter([device](const gucc::disk::BlockDevice& dev) { return dev.type == "part"sv && dev.pkname == device; })
        | std::ranges::views::transform(to_partition_entry)
        | std::ranges::to<std::vector<PartitionEntry>>();
    std::ranges::sort(partitions, {}, &PartitionEntry::start_bytes);
    return partitions;
}

auto free_regions(std::uint64_t total, const std::vector<PartitionEntry>& partitions) noexcept -> std::vector<FreeSpaceRegion> {
    if (total <= 2 * kEdgeReserveBytes) {
        return {};
    }
    std::vector<FreeSpaceRegion> gaps;
    const auto add_gap = [&gaps](std::uint64_t start, std::uint64_t end_exclusive) {
        if (end_exclusive > start && end_exclusive - start >= kMinFreeBytes) {
            gaps.push_back({.start_bytes = start, .end_bytes = end_exclusive - 1, .size_bytes = end_exclusive - start});
        }
    };
    auto cursor = kEdgeReserveBytes;
    for (const auto& part : partitions) {
        if (part.size_bytes == 0) {
            continue;
        }
        add_gap(cursor, part.start_bytes);
        cursor = std::max(cursor, part.end_bytes + 1);
    }
    add_gap(cursor, total - kEdgeReserveBytes);
    return gaps;
}

auto list_free_space(std::string_view device) noexcept -> std::vector<FreeSpaceRegion> {
    const auto total = gucc::disk::query_block_device(device)
                           .and_then([](const gucc::disk::BlockDevice& dev) { return dev.size; })
                           .value_or(0);
    return free_regions(total, list_partitions(device));
}

auto shrinkable_bounds(std::string_view device, std::uint32_t number,
    std::string_view fstype, std::uint64_t current_size_bytes) noexcept
    -> std::expected<std::pair<std::uint64_t, std::uint64_t>, std::string> {
    const auto partitions = list_partitions(device);
    const auto* entry     = gucc::utils::find_ptr(partitions, number, &PartitionEntry::number);
    if (entry == nullptr) {
        return std::unexpected(fmt::format(FMT_COMPILE("{} has no partition {}"), device, number));
    }
    // the size probes need an unmounted filesystem
    if (!entry->mountpoints.empty()) {
        return std::unexpected(fmt::format(FMT_COMPILE("{} is mounted at {}, unmount it first"), entry->device, fmt::join(entry->mountpoints, ", ")));
    }
    if (!is_shrinkable(fstype)) {
        return std::unexpected(fmt::format(FMT_COMPILE("only ext4 and ntfs can be shrunk, {} holds '{}'"), entry->device, fstype));
    }
    return shrink_floor(entry->device, fstype).and_then([&entry, current_size_bytes](std::uint64_t floor) -> std::expected<std::pair<std::uint64_t, std::uint64_t>, std::string> {
        if (floor >= current_size_bytes) {
            return std::unexpected(fmt::format(FMT_COMPILE("{} needs {} bytes, there is no room to shrink it"), entry->device, floor));
        }
        return std::pair{floor, current_size_bytes};
    });
}

auto validate_partition_plan(const DiskSnapshot& disk, const std::vector<PartitionOp>& ops,
    const std::vector<StagedMount>& mounts, bool is_efi) noexcept
    -> std::expected<void, std::vector<std::string>> {
    std::vector<std::string> errors;
    check_plan(disk, ops, mounts, is_efi, errors);
    if (!errors.empty()) {
        return std::unexpected(std::move(errors));
    }
    return {};
}

auto apply_partition_plan(std::string_view device, const std::vector<PartitionOp>& ops,
    const std::vector<StagedMount>& mounts, bool is_efi) noexcept
    -> std::expected<MountSelections, std::string> {
    // refuse before the first destructive op
    std::vector<std::string> errors;
    const auto snapshot = snapshot_disk(device, ops, errors);
    const auto replay   = check_plan(snapshot, ops, mounts, is_efi, errors);
    if (!errors.empty()) {
        return std::unexpected(fmt::format(FMT_COMPILE("refusing the partition plan for {}:\n  - {}"), device, fmt::join(errors, "\n  - ")));
    }

    std::string created;
    auto expected_number = replay.created.begin();
    for (const auto& op : ops) {
        if (auto res = apply_partition_op(device, op, created); !res) {
            return std::unexpected(std::move(res).error());
        }
        if (op.kind != PartitionOp::Kind::Create) {
            continue;
        }
        // later ops and mounts address partitions by the replayed numbers
        if (const auto number = gucc::disk::parse_partition_number(created); number != *expected_number) {
            return std::unexpected(fmt::format(FMT_COMPILE("parted numbered the new partition {} as {}, the plan expected {}"), created, number, *expected_number));
        }
        ++expected_number;
    }

    PartitionPlan plan{};
    for (const auto& mount : mounts) {
        auto path = mount.created ? created : mount.device;
        if (mount.luks) {
            const LuksFormatRequest luks{
                .device      = path,
                .mapper_name = mount.luks_mapper_name,
                .passphrase  = mount.luks_passphrase,
                .extra_flags = {},
                .version     = mount.luks_version,
            };
            if (auto res = encrypt_partition(luks); !res) {
                return std::unexpected(std::move(res).error());
            }
            path = gucc::disk::mapper_path(mount.luks_mapper_name);
        }
        if (mount.mountpoint == "/"sv) {
            plan.root = {.device = std::move(path), .fstype = mount.fstype, .mkfs_command = {}, .mount_opts = mount.mount_opts, .format_requested = mount.format_requested};
        } else if (mount.is_esp) {
            plan.esp = {.device = std::move(path), .mountpoint = mount.mountpoint.empty() ? "/boot/efi" : mount.mountpoint, .format_requested = mount.format_requested};
        } else {
            plan.additional.push_back({.device = std::move(path), .mountpoint = mount.mountpoint, .fstype = mount.fstype, .mkfs_command = {}, .mount_opts = mount.mount_opts, .format_requested = mount.format_requested});
        }
    }
    if (plan.root.fstype == "btrfs"sv) {
        plan.btrfs_subvolumes = default_btrfs_layout();
    }
    return finalize_plan(std::move(plan));
}

}  // namespace cachyos::installer::partition_planner
