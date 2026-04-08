#include "cachyos/headless_plan.hpp"

#include "cachyos/disk.hpp"
#include "cachyos/partition_planner.hpp"
#include "detail/bootloader_name.hpp"
#include "detail/fs_name.hpp"

// import gucc
#include "gucc/partition_config.hpp"
#include "gucc/partitioning.hpp"
#include "gucc/ranges_utils.hpp"
#include "gucc/string_utils.hpp"
#include "gucc/system_query.hpp"

#include <algorithm>    // for sort, count_if, find
#include <cstdint>      // for uint32_t
#include <iterator>     // for back_inserter
#include <optional>     // for optional
#include <ranges>       // for ranges::*
#include <string_view>  // for string_view
#include <utility>      // for move

#include <fmt/compile.h>
#include <fmt/format.h>

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

using cachyos::installer::bootloader_from_name;
using cachyos::installer::InstallerConfig;
using cachyos::installer::partition_fs_name;
using cachyos::installer::PartitionConfig;
using cachyos::installer::PartitionType;
using cachyos::installer::StagedMount;

struct NumberedPartition final {
    std::uint32_t number{};
    const PartitionConfig* config{};
};

// pair each declared partition with its number
[[nodiscard]] auto number_partitions(const std::vector<PartitionConfig>& partitions,
    std::string_view device, std::vector<std::string>& errors) noexcept -> std::vector<NumberedPartition> {
    std::vector<NumberedPartition> numbered{};
    numbered.reserve(partitions.size());

    for (const auto& part : partitions) {
        const auto number = gucc::disk::parse_partition_number(part.name);
        if (number == 0) {
            errors.push_back(fmt::format(FMT_COMPILE("partition '{}': name does not end in a partition number"), part.name));
            continue;
        }
        const auto& expected = gucc::disk::insert_partition_number(device, number);
        if (expected != part.name) {
            errors.push_back(fmt::format(FMT_COMPILE("partition '{}' is not partition {} of device '{}' (that would be '{}')"),
                part.name, number, device, expected));
            continue;
        }
        numbered.push_back(NumberedPartition{.number = number, .config = &part});
    }

    return numbered;
}

void validate_contiguous_numbering(const std::vector<NumberedPartition>& sorted,
    std::vector<std::string>& errors) noexcept {
    for (const auto& [index, entry] : sorted | std::ranges::views::enumerate) {
        const auto expected = static_cast<std::uint32_t>(index) + 1U;
        if (entry.number == expected) {
            continue;
        }
        if (index > 0 && gucc::utils::index_viewable_range(sorted, index - 1)->number == entry.number) {
            errors.push_back(fmt::format(FMT_COMPILE("partition '{}': number {} is declared twice"),
                entry.config->name, entry.number));
        } else {
            errors.push_back(fmt::format(FMT_COMPILE("partition '{}': partition numbers must run 1..{} without gaps, expected number {} here"),
                entry.config->name, sorted.size(), expected));
        }
    }
}

[[nodiscard]] auto to_gucc_partition(const InstallerConfig& cfg, const PartitionConfig& part, gucc::fs::DiskKind disk) noexcept
    -> gucc::fs::Partition {
    const auto fs_name = partition_fs_name(cfg, part);
    const auto fs_type = gucc::fs::string_to_filesystem_type(fs_name);
    return gucc::fs::Partition{
        .fstype     = std::string{fs_name},
        .mountpoint = part.mountpoint,
        .uuid_str   = {},
        .device     = part.name,
        .size       = part.size,
        .mount_opts = cfg.mount_opts.value_or(gucc::fs::get_default_mount_opts(fs_type, disk)),
    };
}

// root inherits 'fs_name', mounts without options get the CreateLayout defaults
[[nodiscard]] auto edit_layout_from_config(const InstallerConfig& cfg, std::string_view root_fs, gucc::fs::DiskKind disk,
    std::vector<std::string>& errors) noexcept -> cachyos::installer::partition_strategy::EditLayout {
    auto mounts = cfg.partition_edits->mounts;
    for (auto& mount : mounts) {
        if (mount.mountpoint == "/"sv) {
            if (mount.fstype.empty()) {
                mount.fstype = std::string{root_fs};
            } else if (!root_fs.empty() && mount.fstype != root_fs) {
                errors.push_back(fmt::format(FMT_COMPILE("the '/' mount of 'partition_edits' is '{}', but 'fs_name' is '{}'"), mount.fstype, root_fs));
            }
        }
        if (mount.mount_opts.empty() && !mount.is_esp && !mount.fstype.empty()) {
            mount.mount_opts = cfg.mount_opts.value_or(gucc::fs::get_default_mount_opts(gucc::fs::string_to_filesystem_type(mount.fstype), disk));
        }
    }

    // only GRUB unlocks LUKS itself
    const auto bootloader = bootloader_from_name(cfg.bootloader);
    const auto* root      = gucc::utils::find_ptr(mounts, "/"sv, &StagedMount::mountpoint);
    if (root != nullptr && root->luks && bootloader != gucc::bootloader::BootloaderType::Grub
        && !std::ranges::contains(mounts, "/boot"sv, &StagedMount::mountpoint)) {
        errors.push_back(fmt::format(FMT_COMPILE("bootloader '{}' cannot read /boot on the encrypted root"),
            gucc::bootloader::bootloader_to_string(bootloader)));
    }

    return {.device = cfg.device.value_or(""s), .ops = cfg.partition_edits->ops, .mounts = std::move(mounts), .btrfs_subvolumes = std::nullopt};
}

// checks about the partition set as a whole, not a single entry
void validate_layout(const InstallerConfig& cfg, const std::vector<NumberedPartition>& sorted, bool is_efi,
    std::vector<std::string>& errors) noexcept {
    const auto count_of_type = [&sorted](PartitionType type) {
        auto functor = [](const NumberedPartition& entry) { return entry.config->type; };
        return std::ranges::count(sorted, type, std::move(functor));
    };

    if (const auto roots = count_of_type(PartitionType::Root); roots != 1) {
        errors.push_back(fmt::format(FMT_COMPILE("expected exactly one partition of type 'root', found {}"), roots));
    }

    const auto boots = count_of_type(PartitionType::Boot);
    if (is_efi && boots != 1) {
        errors.push_back(fmt::format(FMT_COMPILE("a UEFI install needs exactly one partition of type 'boot', found {}"), boots));
    } else if (boots > 1) {
        errors.push_back(fmt::format(FMT_COMPILE("expected at most one partition of type 'boot', found {}"), boots));
    }

    for (const auto& [index, entry] : sorted | std::ranges::views::enumerate) {
        const auto& part   = *entry.config;
        const auto fs_name = partition_fs_name(cfg, part);
        if (gucc::fs::string_to_filesystem_type(fs_name) == gucc::fs::FilesystemType::Unknown) {
            errors.push_back(fmt::format(FMT_COMPILE("partition '{}': unknown filesystem '{}'"), part.name, fs_name));
        }

        // reject percentages
        if (const auto size = gucc::utils::trim(part.size); gucc::utils::contains(size, "%"sv) && size != "100%"sv) {
            errors.push_back(fmt::format(FMT_COMPILE("partition '{}': size '{}' is not supported; use a byte size (e.g. '512M', '100G') or '100%' for the rest of the disk"), part.name, part.size));
        }

        // a duplicate mountpoint means one gets shadowed by the other at mount
        // time. only report the later of each pair
        if (part.mountpoint.empty()) {
            continue;
        }
        const auto preceding_end = gucc::utils::index_viewable_range(sorted, index);
        const auto earlier       = std::ranges::find(std::ranges::begin(sorted), preceding_end, part.mountpoint,
            [](const NumberedPartition& entry) { return entry.config->mountpoint; });
        if (earlier != preceding_end) {
            errors.push_back(fmt::format(FMT_COMPILE("partitions '{}' and '{}' both claim mountpoint '{}'"),
                earlier->config->name, part.name, part.mountpoint));
        }
    }
}

}  // namespace

namespace cachyos::installer {

auto headless_strategy_from_config(const InstallerConfig& cfg, bool is_efi) noexcept
    -> std::expected<PartitionStrategy, std::vector<std::string>> {
    std::vector<std::string> errors{};

    const auto& device = cfg.device.value_or(""s);
    if (device.empty()) {
        errors.emplace_back("'device' is required: there is no target disk to prepare");
    }

    const auto root_fs = root_fs_name(cfg);
    const auto is_ssd  = gucc::disk::is_device_ssd(device);
    const auto disk    = gucc::fs::disk_kind(device, is_ssd);

    std::vector<gucc::fs::Partition> converted_parts{};
    if (cfg.partition_edits) {
        if (!cfg.partitions.empty()) {
            errors.emplace_back("'partition_edits' and 'partitions' cannot both be set");
        }
        if (cfg.allow_auto_partition) {
            errors.emplace_back("'partition_edits' and 'allow_auto_partition' cannot both be set");
        }
    } else if (cfg.partitions.empty()) {
        if (!cfg.allow_auto_partition) {
            errors.push_back(fmt::format(FMT_COMPILE("'partitions' is empty and 'allow_auto_partition' is not set; refusing to erase '{}' and guess a layout"), device));
        }
        if (!errors.empty()) {
            return std::unexpected(std::move(errors));
        }
        const auto mode = is_efi ? InstallContext::SystemMode::UEFI : InstallContext::SystemMode::BIOS;
        if (auto schema = default_partition_schema(device, mode, bootloader_from_name(cfg.bootloader), gucc::fs::string_to_filesystem_type(root_fs), is_ssd)) {
            converted_parts = *std::move(schema);
        } else {
            errors.push_back(fmt::format(FMT_COMPILE("'allow_auto_partition' with 'fs_name' '{}': {}"), root_fs, schema.error()));
        }
    } else {
        auto numbered = number_partitions(cfg.partitions, device, errors);
        std::ranges::sort(numbered, {}, &NumberedPartition::number);
        validate_contiguous_numbering(numbered, errors);
        validate_layout(cfg, numbered, is_efi, errors);

        converted_parts = numbered
            | std::ranges::views::transform([&cfg, disk](const NumberedPartition& entry) {
                  return to_gucc_partition(cfg, *entry.config, disk);
              })
            | std::ranges::to<std::vector<gucc::fs::Partition>>();
    }

    // the root filesystem volume layout
    const bool root_is_btrfs = root_fs == "btrfs"sv;
    const bool root_is_zfs   = root_fs == "zfs"sv;

    std::vector<gucc::fs::BtrfsSubvolume> btrfs_subvolumes{};
    if (!cfg.subvolumes.empty()) {
        if (!root_is_btrfs) {
            errors.push_back(fmt::format(FMT_COMPILE("'subvolumes' requires a btrfs root filesystem, but root is '{}'"), root_fs));
        } else {
            btrfs_subvolumes = partition_planner::convert_subvolumes<gucc::fs::BtrfsSubvolume>(cfg.subvolumes);
        }
    } else if (root_is_btrfs && cfg.use_default_subvolumes) {
        btrfs_subvolumes = cachyos::installer::default_btrfs_subvolumes();
    }

    // zfs special handling
    std::optional<gucc::fs::ZfsSetupConfig> zfs_setup{};
    if (root_is_zfs && cfg.partition_edits) {
        errors.emplace_back("'partition_edits' cannot set up a zfs root; use 'partitions' or 'allow_auto_partition'");
    } else if (root_is_zfs) {
        // Calamares' grub override sets allowZfsEncryption: false
        if (cfg.zfs_passphrase && bootloader_from_name(cfg.bootloader) == gucc::bootloader::BootloaderType::Grub) {
            errors.emplace_back("GRUB cannot unlock a natively encrypted zfs root; pick another bootloader or drop 'zfs_passphrase'");
        }
        zfs_setup = default_zfs_setup(kDefaultZpoolName, cfg.zfs_passphrase);
    } else if (cfg.zfs_passphrase) {
        errors.push_back(fmt::format(FMT_COMPILE("'zfs_passphrase' requires a zfs root filesystem, but root is '{}'"), root_fs));
    }

    if (cfg.luks_passphrase && cfg.partition_edits) {
        errors.emplace_back("with 'partition_edits', set 'luks_passphrase' on the mount to encrypt");
    } else if (cfg.luks_passphrase) {
        if (cfg.luks_passphrase->empty()) {
            errors.emplace_back("'luks_passphrase' is empty");
        }
        if (root_is_zfs) {
            errors.emplace_back("use 'zfs_passphrase' instead of 'luks_passphrase' for ZFS root");
        }
        // only GRUB unlocks LUKS itself
        const auto bootloader = bootloader_from_name(cfg.bootloader);
        if (bootloader != gucc::bootloader::BootloaderType::Grub && !std::ranges::contains(converted_parts, "/boot"sv, &gucc::fs::Partition::mountpoint)) {
            errors.push_back(fmt::format(FMT_COMPILE("bootloader '{}' cannot read /boot on the encrypted root"),
                gucc::bootloader::bootloader_to_string(bootloader)));
        }
    }

    if (cfg.partition_edits) {
        // checked against the live table by the Partition step, before the first edit
        auto layout = edit_layout_from_config(cfg, root_fs, disk, errors);
        if (!errors.empty()) {
            return std::unexpected(std::move(errors));
        }
        if (root_is_btrfs) {
            layout.btrfs_subvolumes = std::move(btrfs_subvolumes);
        }
        return PartitionStrategy{std::move(layout)};
    }

    // only errors block the install
    auto schema_validation = gucc::disk::validate_partition_schema(converted_parts, device, is_efi);
    std::ranges::move(schema_validation.errors, std::back_inserter(errors));

    if (!errors.empty()) {
        return std::unexpected(std::move(errors));
    }

    return PartitionStrategy{partition_strategy::CreateLayout{
        .device           = device,
        .partitions       = std::move(converted_parts),
        .btrfs_subvolumes = std::move(btrfs_subvolumes),
        .zfs_setup        = std::move(zfs_setup),
        .luks_passphrase  = cfg.luks_passphrase,
    }};
}

}  // namespace cachyos::installer
