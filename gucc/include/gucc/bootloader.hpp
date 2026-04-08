#ifndef BOOTLOADER_HPP
#define BOOTLOADER_HPP

#include "gucc/export.hpp"

#include "gucc/block_devices.hpp"
#include "gucc/error.hpp"

#include <cstdint>

#include <optional>     // for optional
#include <string>       // for string
#include <string_view>  // for string_view
#include <vector>       // for vector

GUCC_EXPORT_BEGIN

namespace gucc::bootloader {

enum class BootloaderType : std::uint8_t {
    Grub,
    SystemdBoot,
    Refind,
    Limine,
};

struct GrubConfig final {
    // e.g GRUB_DEFAULT=0
    std::string default_entry{"0"};
    // e.g GRUB_TIMEOUT=5
    std::int32_t grub_timeout{5};
    // e.g GRUB_DISTRIBUTOR="Arch"
    std::string grub_distributor{"Arch"};
    // e.g GRUB_CMDLINE_LINUX_DEFAULT="loglevel=3 quiet"
    std::string cmdline_linux_default{"loglevel=3 quiet"};
    // e.g GRUB_CMDLINE_LINUX=""
    std::string cmdline_linux{};
    // e.g GRUB_PRELOAD_MODULES="part_gpt part_msdos"
    std::string preload_modules{"part_gpt part_msdos"};
    // e.g #GRUB_ENABLE_CRYPTODISK=y
    std::optional<bool> enable_cryptodisk{};
    // e.g GRUB_TIMEOUT_STYLE=menu
    std::string timeout_style{"menu"};
    // e.g GRUB_TERMINAL_INPUT=console
    std::string terminal_input{"console"};
    // e.g #GRUB_TERMINAL_OUTPUT=console
    std::optional<std::string> terminal_output{};
    // e.g GRUB_GFXMODE=auto
    std::string gfxmode{"auto"};
    // e.g GRUB_GFXPAYLOAD_LINUX=keep
    std::string gfxpayload_linux{"keep"};
    // e.g #GRUB_DISABLE_LINUX_UUID=true
    std::optional<bool> disable_linux_uuid{};
    // e.g GRUB_DISABLE_RECOVERY=true
    bool disable_recovery{true};
    // e.g #GRUB_COLOR_NORMAL="light-blue/black"
    std::optional<std::string> color_normal{};
    // e.g #GRUB_COLOR_HIGHLIGHT="light-cyan/blue"
    std::optional<std::string> color_highlight{};
    // e.g #GRUB_BACKGROUND="/path/to/wallpaper"
    std::optional<std::string> background{};
    // e.g #GRUB_THEME="/path/to/gfxtheme"
    std::optional<std::string> theme{};
    // e.g #GRUB_INIT_TUNE="480 440 1"
    std::optional<std::string> init_tune{};
    // e.g #GRUB_SAVEDEFAULT=true
    std::optional<bool> savedefault{};
    // e.g #GRUB_DISABLE_SUBMENU=y
    std::optional<bool> disable_submenu{};
    // e.g #GRUB_DISABLE_OS_PROBER=false
    std::optional<bool> disable_os_prober{};
};

struct GrubInstallConfig final {
    bool is_efi{};
    bool do_recheck{};
    bool is_removable{};
    bool is_root_on_zfs{};
    std::optional<std::string> device{};
    std::optional<std::string> efi_directory{};
    std::optional<std::string> bootloader_id{};
};

struct SystemdBootInstallConfig final {
    bool is_removable{};
    std::string root_mountpoint;
    std::string efi_directory;
    std::vector<std::string> kernel_params;
};

/// "Other systems and bootloaders" entry of limine.conf.
struct LimineChainload final {
    std::string name;
    /// efi_chainload: guid(<partuuid>):<efi path>
    std::string image_path{};
    /// bios_chainload: drive diskseq (may be empty) and partition number
    std::string drive{};
    std::string partition{};

    constexpr bool operator==(const LimineChainload&) const = default;
};

struct LimineInstallConfig final {
    bool is_efi{true};
    bool is_removable{};
    std::string root_mountpoint;
    std::string boot_mountpoint;
    std::vector<std::string> kernel_params;
    // BIOS-specific: the device to install limine to
    std::optional<std::string> bios_device{};
    // ESP path for /etc/default/limine
    std::optional<std::string> efi_directory{};
    std::vector<LimineChainload> chainloads{};
};

struct RefindInstallConfig final {
    bool is_removable{};
    std::string root_mountpoint;
    std::string boot_mountpoint;
    std::vector<std::string> extra_kernel_versions;
    std::vector<std::string> kernel_params;
};

// Generate grub config into string
auto gen_grub_config(const GrubConfig& grub_config) noexcept -> std::string;

// Writes grub config to file on the system
auto write_grub_config(const GrubConfig& grub_config, std::string_view root_mountpoint) noexcept -> Result<void>;

// Installs and configures grub on system
auto install_grub(const GrubConfig& grub_config, const GrubInstallConfig& grub_install_config, std::string_view root_mountpoint) noexcept -> Result<void>;

// Installs & configures systemd-boot on system
auto install_systemd_boot(const SystemdBootInstallConfig& config) noexcept -> Result<void>;

// <ESP>/loader/loader.conf content, as Calamares bootloader.conf loaderEntries
auto gen_systemd_boot_loader_config() noexcept -> std::string_view;

// Generate refind config into system
auto gen_refind_config(const std::vector<std::string>& kernel_params) noexcept -> std::string;

// Edit refind config with provided extra kernel strings
auto refind_write_extra_kern_strings(std::string_view file_path, const std::vector<std::string>& extra_kernel_versions) noexcept -> Result<void>;

// Installs & configures refind on system
auto install_refind(const RefindInstallConfig& refind_install_config) noexcept -> Result<void>;

// Installs Limine on system
auto install_limine(const LimineInstallConfig& limine_install_config) noexcept -> Result<void>;

// Generate /etc/default/limine (limine entry) content
auto gen_limine_entry_config(const std::vector<std::string>& kernel_params, std::optional<std::string_view> esp_path = std::nullopt) noexcept -> std::string;

// Generate <ESP>/limine.conf content; kernel entries are added later by limine-update
auto gen_limine_config(const LimineInstallConfig& config, std::string_view machine_id) noexcept -> std::string;

/// Chainload entries from `os-prober` lines `<dev>[@<efi path>]:<name>:<short>:<type>`.
/// EFI keeps `@` lines, BIOS the rest (as Calamares); BIOS lines on partitions
/// mounted under @p target_root are the target itself and dropped.
auto os_prober_chainloads(std::string_view os_prober_output, const std::vector<disk::BlockDevice>& devices,
    bool is_efi, std::string_view target_root, std::string_view sysfs = "/sys") noexcept -> std::vector<LimineChainload>;

// Convert string to BootloaderType
auto bootloader_from_string(std::string_view name) noexcept -> std::optional<BootloaderType>;

// Convert BootloaderType to string
auto bootloader_to_string(BootloaderType type) noexcept -> std::string_view;

auto clear_bios_boot(std::string_view device) noexcept -> Result<void>;

}  // namespace gucc::bootloader

namespace gucc::bootloader::detail {

[[nodiscard]] auto set_refind_extra_kern_strings(std::string_view content, const std::vector<std::string>& extra_kernel_versions) noexcept -> std::string;

}  // namespace gucc::bootloader::detail

GUCC_EXPORT_END

#endif  // BOOTLOADER_HPP
