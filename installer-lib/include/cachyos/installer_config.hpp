#ifndef INSTALLER_CONFIG_HPP
#define INSTALLER_CONFIG_HPP

#include "cachyos/export.hpp"

#include "cachyos/config.hpp"
#include "cachyos/types.hpp"

#include <cstdint>      // for int32_t
#include <expected>     // for expected
#include <optional>     // for optional
#include <string>       // for string
#include <string_view>  // for string_view
#include <vector>       // for vector

CACHYOS_INSTALLER_EXPORT_BEGIN

namespace cachyos::installer {

/// Valid partition types.
enum class PartitionType : std::uint8_t {
    Root,
    Boot,
    Additional
};

/// Converts a string to PartitionType.
/// @param type_str The string representation of the partition type.
/// @return The PartitionType or std::nullopt if invalid.
[[nodiscard]] auto partition_type_from_string(std::string_view type_str) noexcept
    -> std::optional<PartitionType>;

/// Converts PartitionType to string.
[[nodiscard]] auto partition_type_to_string(PartitionType type) noexcept -> std::string_view;

/// Configuration for a single partition.
struct PartitionConfig {
    std::string name;
    std::string mountpoint;
    std::string size;
    std::string fs_name;
    PartitionType type{PartitionType::Additional};

    friend auto operator==(const PartitionConfig&, const PartitionConfig&) -> bool = default;
};

/// Configuration for a single btrfs subvolume.
struct SubvolumeConfig {
    std::string subvolume;
    std::string mountpoint;
};

/// Edits to the existing partition table of `device`, see docs/config.md.
///
/// Mounts name partitions by device path. A partition a Create op makes gets
/// the lowest number unused at that point, as parted assigns it.
struct PartitionEditsConfig {
    std::vector<PartitionOp> ops;
    std::vector<StagedMount> mounts;
};

/// Main installer configuration.
struct InstallerConfig {
    // Install type
    std::int32_t menus{2};
    bool headless_mode{false};
    bool server_mode{false};

    // Device and filesystem
    std::optional<std::string> device{};
    std::optional<std::string> fs_name{};
    std::vector<PartitionConfig> partitions{};
    std::vector<SubvolumeConfig> subvolumes{};
    bool use_default_subvolumes{true};
    std::optional<std::string> mount_opts{};

    /// Lets the installer erase `device` and pick a layout on its own.
    /// Only consulted when `partitions` is empty. Defaults to false, so a config
    /// that forgot its layout fails instead of wiping the named disk.
    bool allow_auto_partition{false};

    /// Alongside/Replace/Manual: edit the table instead of erasing it.
    /// Excludes `partitions` and `allow_auto_partition`.
    std::optional<PartitionEditsConfig> partition_edits{};

    /// Encrypt the swap partition on the installed system.
    bool encrypt_swap{false};

    /// Reuse the live environment's package cache for the target.
    bool hostcache{true};

    // System settings
    std::optional<std::string> hostname{};
    std::optional<std::string> locale{};
    /// LC_* format categories; unset follows `locale`.
    std::optional<std::string> formats_locale{};
    std::optional<std::string> xkbmap{};
    std::optional<std::string> xkb_model{};
    /// A variant of the `xkbmap` layout.
    std::optional<std::string> xkb_variant{};
    std::optional<std::string> console_keymap{};
    std::optional<std::string> timezone{};

    // User settings
    std::optional<std::string> user_name{};
    /// GECOS comment of the user.
    std::optional<std::string> user_full_name{};
    std::optional<std::string> user_pass{};
    std::optional<std::string> user_shell{};
    /// Unset reuses `user_pass`.
    std::optional<std::string> root_pass{};

    /// Passphrase for native ZFS encryption of the root pool.
    std::optional<std::string> zfs_passphrase{};
    /// Passphrase for LUKS2 on the root partition.
    std::optional<std::string> luks_passphrase{};

    // Packages
    std::optional<std::string> kernel{};
    std::optional<std::string> desktop{};
    std::optional<std::string> bootloader{};
    /// Installed in one transaction after the desktop or server packages.
    std::vector<std::string> additional_packages{};
    /// Dropped from the base and desktop package lists.
    std::vector<std::string> excluded_packages{};

    // Server Edition
    std::optional<std::string> server_profile{};
    std::vector<std::string> ssh_authorized_keys{};
    std::vector<std::string> server_extra_packages{};
    std::vector<std::uint16_t> server_extra_tcp_ports{};
    std::vector<std::uint16_t> server_extra_udp_ports{};
    std::optional<std::string> net_profiles_path{};

    // Optionals
    bool autologin{false};
    std::vector<std::string> user_groups{};
    std::optional<std::string> hw_clock{};
    bool chwd{true};
    bool carry_network{true};
    bool os_prober{true};
    std::vector<std::string> netinstall_groups{};

    // Post-install
    std::optional<std::string> post_install{};
};

/// Parses installer configuration from JSON string content.
/// @param json_content The JSON configuration content.
/// @return InstallerConfig on success, or error string on failure.
[[nodiscard]] auto parse_installer_config(std::string_view json_content) noexcept
    -> std::expected<InstallerConfig, std::string>;

/// Validates that all required fields are present for headless mode.
/// @param config The configuration to validate.
/// @return void on success, or one entry for the missing fields.
[[nodiscard]] auto validate_headless_config(const InstallerConfig& config) noexcept
    -> std::expected<void, std::vector<std::string>>;

/// Returns default InstallerConfig with sensible defaults.
[[nodiscard]] auto get_default_config() noexcept -> InstallerConfig;

/// Field mapping only; no system detection, partition strategy or profile resolution.
[[nodiscard]] auto installer_config_inputs(const InstallerConfig& cfg) noexcept
    -> cachyos::installer::InstallerInputs;

/// Translate a parsed settings `InstallerConfig`.
[[nodiscard]] auto installer_config_to_inputs(const InstallerConfig& cfg) noexcept
    -> std::expected<cachyos::installer::InstallerInputs, std::string>;

}  // namespace cachyos::installer

CACHYOS_INSTALLER_EXPORT_END

#endif  // INSTALLER_CONFIG_HPP
