#ifndef BOOTLOADER_HPP
#define BOOTLOADER_HPP

#include "gucc/export.hpp"

#include "gucc/display_query.hpp"
#include "gucc/error.hpp"

#include <cstdint>

#include <optional>     // for optional
#include <string>       // for string
#include <string_view>  // for string_view
#include <variant>      // for variant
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

struct LimineEfiChainload final {
    std::string name;
    std::string partuuid;
    std::string efi_path;
};

struct LimineBiosChainload final {
    std::string name;
    // partition table id (lsblk PTUUID): disk GUID on GPT, 32-bit hex on MBR
    std::string disk_id;
    bool is_gpt{};
    std::uint32_t partition{};
};

using LimineChainload = std::variant<LimineEfiChainload, LimineBiosChainload>;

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
    // copied next to limine.conf, the theme is written only if that succeeds
    std::optional<std::string> splash_path;
    // OS entry name limine-entry-tool adds kernels under
    std::string os_name{"Linux"};
    std::optional<display::Rotation> interface_rotation;
    // listed under "Other systems and bootloaders"
    std::vector<LimineChainload> other_entries;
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

// Generate refind config into system
auto gen_refind_config(const std::vector<std::string>& kernel_params) noexcept -> std::string;

// Edit refind config with provided extra kernel strings
auto refind_write_extra_kern_strings(std::string_view file_path, const std::vector<std::string>& extra_kernel_versions) noexcept -> Result<void>;

// Installs & configures refind on system
auto install_refind(const RefindInstallConfig& refind_install_config) noexcept -> Result<void>;

// Installs Limine on system
auto install_limine(const LimineInstallConfig& limine_install_config) noexcept -> Result<void>;

// Generate limine.conf
auto gen_limine_config(const LimineInstallConfig& limine_install_config, std::string_view machine_id, std::optional<std::string_view> wallpaper_file) noexcept -> std::string;

// Generate /etc/default/limine (limine entry) content
auto gen_limine_entry_config(const std::vector<std::string>& kernel_params, std::optional<std::string_view> esp_path = std::nullopt) noexcept -> std::string;

// Convert string to BootloaderType
auto bootloader_from_string(std::string_view name) noexcept -> std::optional<BootloaderType>;

// Convert BootloaderType to string
auto bootloader_to_string(BootloaderType type) noexcept -> std::string_view;

// Zero the unused sectors between the MBR and the first partition.
// Does nothing on other partition tables, GPT is stored in these sectors.
auto clear_bios_boot(std::string_view device) noexcept -> Result<void>;

}  // namespace gucc::bootloader

namespace gucc::bootloader::detail {

[[nodiscard]] auto set_refind_extra_kern_strings(std::string_view content, const std::vector<std::string>& extra_kernel_versions) noexcept -> std::string;

}  // namespace gucc::bootloader::detail

GUCC_EXPORT_END

#endif  // BOOTLOADER_HPP
