#ifndef CACHYOS_INSTALLER_TYPES_HPP
#define CACHYOS_INSTALLER_TYPES_HPP

#include "cachyos/export.hpp"

// import gucc
#include "gucc/bootloader.hpp"
#include "gucc/btrfs.hpp"
#include "gucc/luks.hpp"
#include "gucc/partition.hpp"
#include "gucc/server_profiles.hpp"
#include "gucc/zfs_types.hpp"

#include <cstdint>      // for int32_t, uint8_t, uint32_t, uint64_t
#include <functional>   // for function
#include <optional>     // for optional
#include <string>       // for string
#include <string_view>  // for string_view
#include <variant>      // for variant
#include <vector>       // for vector

CACHYOS_INSTALLER_EXPORT_BEGIN

namespace cachyos::installer {

// Default net-profile source URLs.
inline constexpr std::string_view kDefaultNetProfilesUrl{"https://raw.githubusercontent.com/CachyOS/New-Cli-Installer/master/net-profiles.toml"};
inline constexpr std::string_view kDefaultNetProfilesFallbackUrl{"file:///var/lib/cachyos-installer/net-profiles.toml"};

// Server Edition profile source URLs.
inline constexpr std::string_view kDefaultServerProfilesUrl{"https://raw.githubusercontent.com/CachyOS/New-Cli-Installer/master/server-profiles.toml"};
inline constexpr std::string_view kDefaultServerProfilesFallbackUrl{"file:///var/lib/cachyos-installer/server-profiles.toml"};

/// User-supplied root-partition choice consumed by the mount step.
struct RootPartitionSelection {
    std::string device;
    std::string fstype;
    std::string mkfs_command;
    std::string mount_opts;
    bool format_requested{};
};

/// User-supplied swap choice (none, swapfile, or partition).
struct SwapSelection {
    enum class Type : std::uint8_t {
        None,
        Swapfile,
        Partition
    };

    Type type{Type::None};
    std::string device;
    std::string swapfile_size;
    bool needs_mkswap{};
};

/// User-supplied EFI System Partition choice.
struct EspSelection {
    std::string device;
    std::string mountpoint;
    bool format_requested{};
};

/// User-supplied additional partition (e.g. /home, /var).
struct AdditionalPartSelection {
    std::string device;
    std::string mountpoint;
    std::string fstype;
    std::string mkfs_command;
    std::string mount_opts;
    bool format_requested{};
};

/// Full set of partition/mount choices, produced by a frontend planner and
/// consumed by the orchestrator's `Partition` step.
struct MountSelections {
    RootPartitionSelection root;
    SwapSelection swap;
    EspSelection esp;
    std::vector<AdditionalPartSelection> additional;
    std::vector<gucc::fs::BtrfsSubvolume> btrfs_subvolumes;
};

/// @brief One pending partition table edit.
struct PartitionOp {
    enum class Kind : std::uint8_t {
        Create,    ///< new partition in [start_bytes, end_bytes], optionally formatted and flagged
        Delete,    ///< remove `number`
        Resize,    ///< shrink `number`: filesystem to size_bytes, partition end to end_bytes
        Format,    ///< format `number` as fstype
        SetFlag,   ///< set `flags` (a single flag) on `number` to flag_state
        SetLabel,  ///< set filesystem label of `number`
        NewTable,  ///< write an empty `table_type` table
    };
    Kind kind{};
    std::uint32_t number{};
    std::uint64_t start_bytes{};
    std::uint64_t end_bytes{};  ///< inclusive
    std::uint64_t size_bytes{};
    std::string fstype;
    std::string label;
    std::string flags;  ///< comma list for Create
    bool flag_state{true};
    std::string table_type;  ///< "gpt" or "msdos"
};

/// @brief A mount wanted once the partition ops ran.
///
/// A `created` row is the partition made by the last Create op. With `luks`
/// the partition is encrypted and opened as `luks_mapper_name` first, so its
/// Create op must leave fstype empty and the row must request a format.
struct StagedMount {
    bool created{};          ///< device comes from the last Create op
    std::string device;      ///< existing partition, when !created
    std::string mountpoint;  ///< "/", "/boot/efi", "/home", ...
    std::string fstype;
    bool format_requested{};
    std::string mount_opts;
    bool is_esp{};
    bool luks{};
    std::string luks_passphrase;
    std::string luks_mapper_name;  ///< without /dev/mapper/
    gucc::crypto::LuksVersion luks_version{gucc::crypto::LuksVersion::Luks2};
};

/// How the target disk gets prepared.
namespace partition_strategy {

    /// Partitions are already formatted and mounted by the caller.
    struct UseExisting final { };

    /// Partitions already exist. Formats and mounts
    /// without touching partition table.
    struct ApplyLayout final {
        MountSelections selections;
    };

    /// Create @p partitions on @p device, then format and mount them.
    /// @warning erases the partition table on @p device.
    struct CreateLayout final {
        std::string device;
        std::vector<gucc::fs::Partition> partitions;
        std::vector<gucc::fs::BtrfsSubvolume> btrfs_subvolumes;
        std::optional<gucc::fs::ZfsSetupConfig> zfs_setup;
        std::optional<std::string> luks_passphrase;
    };

    /// Run @p ops on the existing table of @p device, then format and mount
    /// @p mounts. Alongside, Replace and Manual partitioning.
    /// @warning destructive for every partition @p ops touch.
    struct EditLayout final {
        std::string device;
        std::vector<PartitionOp> ops;
        std::vector<StagedMount> mounts;
        /// btrfs root layout. nullopt picks the CachyOS default.
        std::optional<std::vector<gucc::fs::BtrfsSubvolume>> btrfs_subvolumes;
    };

}  // namespace partition_strategy

using PartitionStrategy = std::variant<
    partition_strategy::UseExisting,
    partition_strategy::ApplyLayout,
    partition_strategy::CreateLayout,
    partition_strategy::EditLayout>;

/// Crypto/LUKS/LVM state detected from the system.
struct CryptoState {
    bool is_luks{};
    bool is_lvm{};
    bool is_fde{};

    std::string luks_dev;
    std::string luks_name;
    std::string luks_uuid;
    std::string luks_root_name;

    std::int32_t lvm_sep_boot{0};
};

/// Contains explicit typed params instead of reading global state.
struct InstallContext {
    /// Modes to define installer boot process.
    enum class SystemMode : std::uint8_t {
        UEFI,
        BIOS,
    };

    // Mounting
    std::string mountpoint{"/mnt"};
    std::string device;

    // System
    SystemMode system_mode{SystemMode::UEFI};
    bool hostcache{true};

    [[nodiscard]] constexpr auto is_uefi() const noexcept -> bool { return system_mode == SystemMode::UEFI; }

    // Partitions
    std::vector<gucc::fs::Partition> partition_schema;
    std::string swap_device;
    std::string uefi_mount;
    std::vector<std::string> zfs_zpool_names;
    /// LUKS mappers the Partition step opened.
    std::vector<std::string> luks_mappers;
    bool zfs_encrypted{false};

    /// How the Partition step prepares the target disk.
    PartitionStrategy strategy{partition_strategy::UseExisting{}};

    bool encrypt_swap{false};

    // Bootloader
    gucc::bootloader::BootloaderType bootloader{gucc::bootloader::BootloaderType::Grub};

    // Crypto
    CryptoState crypto;

    // Installation
    std::string kernel;
    std::string desktop;
    std::string filesystem_name;
    std::string keymap{"us"};
    bool server_mode{};

    // Server Edition
    std::string server_profile;
    std::vector<std::string> ssh_authorized_keys;
    std::vector<std::string> server_extra_packages;
    std::vector<std::uint16_t> server_extra_tcp_ports;
    std::vector<std::uint16_t> server_extra_udp_ports;

    // Server net profiles
    std::string server_profiles_url{kDefaultServerProfilesUrl};
    std::string server_profiles_fallback_url{kDefaultServerProfilesFallbackUrl};

    /// Server edition profile for the session
    std::optional<gucc::profile::ResolvedServerProfile> resolved_server;

    /// When true, run `chwd -a` against the target after the desktop step
    /// to install every hardware-driver profile applicable to the detected
    /// hardware.
    bool install_chwd_profiles{false};

    /// When true, GRUB's os-prober is disabled (no other-OS detection).
    bool disable_os_prober{false};

    /// Optional netinstall group names.
    std::vector<std::string> netinstall_groups;

    /// Installed in one transaction after the desktop or server packages.
    std::vector<std::string> additional_packages;
    /// Dropped from the base and desktop package lists.
    std::vector<std::string> excluded_packages;

    // Network profiles
    std::string net_profiles_url{kDefaultNetProfilesUrl};
    std::string net_profiles_fallback_url{kDefaultNetProfilesFallbackUrl};
    std::string net_profiles_user_path;

    /// Carry the live ISO's NetworkManager system-connections into the target.
    bool carry_live_network{true};

    /// Host script run while the target is still mounted.
    std::string post_install_script;
};

/// Progress event types reported by library operations.
enum class ProgressEventType : std::uint8_t {
    Started,
    Running,
    Completed,
    Failed,
    Cancelled,
};

/// A progress event emitted during long-running operations.
struct ProgressEvent {
    ProgressEventType type{ProgressEventType::Running};
    std::string message;
    /// 0.0 to 1.0; negative means indeterminate
    double fraction{-1.0};
};

using ProgressCallback = std::function<void(const ProgressEvent&)>;

/// Validation result from final_check and similar operations.
struct ValidationResult {
    bool success{};
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
};

/// System information detected at startup.
struct SystemInfo {
    InstallContext::SystemMode system_mode{InstallContext::SystemMode::UEFI};
};

/// System-level settings to apply to the installed system.
struct SystemSettings {
    /// Modes for chrony/timed.
    enum class HwClock : std::uint8_t {
        UTC,
        Localtime,
    };
    std::string hostname;
    std::string locale;
    /// Empty follows `locale`.
    std::string formats_locale;
    std::string xkbmap;
    std::string xkb_model;
    std::string xkb_variant;
    std::string keymap;
    std::string timezone;
    std::optional<HwClock> hw_clock{};
};

/// User account settings.
struct UserSettings {
    std::string username;
    std::string full_name;
    std::string password;
    std::string shell;
    /// Supplementary groups added to the new user. Empty falls back to the
    /// CachyOS default; pass an explicit list to override.
    std::vector<std::string> groups;
    bool autologin{};
};

}  // namespace cachyos::installer

CACHYOS_INSTALLER_EXPORT_END

#endif  // CACHYOS_INSTALLER_TYPES_HPP
