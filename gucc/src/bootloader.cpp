#include "gucc/bootloader.hpp"
#include "detail/initcpio_impl.hpp"
#include "gucc/conf.hpp"
#include "gucc/file_utils.hpp"
#include "gucc/initcpio.hpp"
#include "gucc/io_utils.hpp"
#include "gucc/kernel_params.hpp"
#include "gucc/string_utils.hpp"

#include <algorithm>   // for find
#include <filesystem>  // for exists, read_symlink
#include <ranges>      // for ranges::*
#include <string>      // for string
#include <utility>     // for pair

#include <fmt/compile.h>
#include <fmt/format.h>
#include <fmt/ranges.h>

#include <spdlog/spdlog.h>

using namespace std::string_literals;
using namespace std::string_view_literals;

#define CONV_REQ_F(needle, f)               \
    if (line.starts_with(needle)) {         \
        return fmt::format(needle "{}", f); \
    }
#define CONV_REQ_F_S(needle, f)                 \
    if (line.starts_with(needle)) {             \
        return fmt::format(needle "\"{}\"", f); \
    }
#define CONV_OPT_F(needle, f, default_val)         \
    if (line.starts_with(needle)) {                \
        if (f) {                                   \
            return fmt::format(needle "{}", *(f)); \
        }                                          \
        return {"#" needle default_val};           \
    }
#define CONV_OPT_F_S(needle, f, default_val)           \
    if (line.starts_with(needle)) {                    \
        if (f) {                                       \
            return fmt::format(needle "\"{}\"", *(f)); \
        }                                              \
        return {"#" needle "\"" default_val "\""};     \
    }
#define CONV_REQ_B(needle, f)                                            \
    if (line.starts_with(needle)) {                                      \
        return fmt::format(needle "{}", convert_boolean_val(needle, f)); \
    }
#define CONV_OPT_B(needle, f, default_val)                                      \
    if (line.starts_with(needle)) {                                             \
        if (f) {                                                                \
            return fmt::format(needle "{}", convert_boolean_val(needle, *(f))); \
        }                                                                       \
        return {"#" needle default_val};                                        \
    }

namespace {

// NOLINTNEXTLINE
static constexpr auto GRUB_DEFAULT_CONFIG = R"(# GRUB boot loader configuration

GRUB_DEFAULT=0
GRUB_TIMEOUT=5
GRUB_DISTRIBUTOR="Arch"
GRUB_CMDLINE_LINUX_DEFAULT="loglevel=3 quiet"
GRUB_CMDLINE_LINUX=""

# Preload both GPT and MBR modules so that they are not missed
GRUB_PRELOAD_MODULES="part_gpt part_msdos"

# Uncomment to enable booting from LUKS encrypted devices
#GRUB_ENABLE_CRYPTODISK=y

# Set to 'countdown' or 'hidden' to change timeout behavior,
# press ESC key to display menu.
GRUB_TIMEOUT_STYLE=menu

# Uncomment to use basic console
GRUB_TERMINAL_INPUT=console

# Uncomment to disable graphical terminal
#GRUB_TERMINAL_OUTPUT=console

# The resolution used on graphical terminal
# note that you can use only modes which your graphic card supports via VBE
# you can see them in real GRUB with the command `videoinfo'
GRUB_GFXMODE=auto

# Uncomment to allow the kernel use the same resolution used by grub
GRUB_GFXPAYLOAD_LINUX=keep

# Uncomment if you want GRUB to pass to the Linux kernel the old parameter
# format "root=/dev/xxx" instead of "root=/dev/disk/by-uuid/xxx"
#GRUB_DISABLE_LINUX_UUID=true

# Uncomment to disable generation of recovery mode menu entries
GRUB_DISABLE_RECOVERY=true

# Uncomment and set to the desired menu colors.  Used by normal and wallpaper
# modes only.  Entries specified as foreground/background.
#GRUB_COLOR_NORMAL="light-blue/black"
#GRUB_COLOR_HIGHLIGHT="light-cyan/blue"

# Uncomment one of them for the gfx desired, a image background or a gfxtheme
#GRUB_BACKGROUND="/path/to/wallpaper"
#GRUB_THEME="/path/to/gfxtheme"

# Uncomment to get a beep at GRUB start
#GRUB_INIT_TUNE="480 440 1"

# Uncomment to make GRUB remember the last selection. This requires
# setting 'GRUB_DEFAULT=saved' above.
#GRUB_SAVEDEFAULT=true

# Uncomment to disable submenus in boot menu
#GRUB_DISABLE_SUBMENU=y

# Probing for other operating systems is disabled for security reasons. Read
# documentation on GRUB_DISABLE_OS_PROBER, if still want to enable this
# functionality install os-prober and uncomment to detect and include other
# operating systems.
#GRUB_DISABLE_OS_PROBER=false
)"sv;
// NOLINTNEXTLINE
static constexpr auto LIMINE_THEME = R"(# CachyOS Limine theme
# Author: diegons490 (https://github.com/diegons490/cachyos-limine-theme)
term_palette: 1e1e2e;f38ba8;a6e3a1;f9e2af;89b4fa;f5c2e7;94e2d5;cdd6f4
term_palette_bright: 585b70;f38ba8;a6e3a1;f9e2af;89b4fa;f5c2e7;94e2d5;cdd6f4
term_background: ffffffff
term_foreground: cdd6f4
term_background_bright: ffffffff
term_foreground_bright: cdd6f4
interface_branding:
wallpaper: boot():/limine-splash.png
)"sv;

constexpr auto convert_boolean_val(std::string_view needle, bool value) noexcept -> std::string_view {
    if (needle == "GRUB_ENABLE_CRYPTODISK="sv || needle == "GRUB_DISABLE_SUBMENU="sv) {
        return value ? "y"sv : "n"sv;
    }
    return value ? "true"sv : "false"sv;
}

auto parse_grub_line(const gucc::bootloader::GrubConfig& grub_config, std::string_view line) noexcept -> std::string {
    if (line.starts_with("#GRUB_")) {
        // uncomment grub setting
        line.remove_prefix(1);
    }

    if (line.starts_with("GRUB_")) {
        CONV_REQ_F("GRUB_DEFAULT=", grub_config.default_entry);
        CONV_REQ_F("GRUB_TIMEOUT=", grub_config.grub_timeout);
        CONV_REQ_F_S("GRUB_DISTRIBUTOR=", grub_config.grub_distributor);
        CONV_REQ_F_S("GRUB_CMDLINE_LINUX_DEFAULT=", grub_config.cmdline_linux_default);
        CONV_REQ_F_S("GRUB_CMDLINE_LINUX=", grub_config.cmdline_linux);
        CONV_REQ_F_S("GRUB_PRELOAD_MODULES=", grub_config.preload_modules);
        CONV_REQ_F("GRUB_TIMEOUT_STYLE=", grub_config.timeout_style);
        CONV_REQ_F("GRUB_TERMINAL_INPUT=", grub_config.terminal_input);
        CONV_OPT_F("GRUB_TERMINAL_OUTPUT=", grub_config.terminal_output, "console");
        CONV_REQ_F("GRUB_GFXMODE=", grub_config.gfxmode);
        CONV_REQ_F("GRUB_GFXPAYLOAD_LINUX=", grub_config.gfxpayload_linux);
        CONV_OPT_F_S("GRUB_COLOR_NORMAL=", grub_config.color_normal, "light-blue/black");
        CONV_OPT_F_S("GRUB_COLOR_HIGHLIGHT=", grub_config.color_highlight, "light-cyan/blue");
        CONV_OPT_F_S("GRUB_BACKGROUND=", grub_config.background, "/path/to/wallpaper");
        CONV_OPT_F_S("GRUB_THEME=", grub_config.theme, "/path/to/gfxtheme");
        CONV_OPT_F_S("GRUB_INIT_TUNE=", grub_config.init_tune, "480 440 1");
        if (gucc::utils::contains(line, "=y") || gucc::utils::contains(line, "=true") || gucc::utils::contains(line, "=false")) {
            // booleans
            CONV_OPT_B("GRUB_ENABLE_CRYPTODISK=", grub_config.enable_cryptodisk, "y");
            CONV_OPT_B("GRUB_DISABLE_LINUX_UUID=", grub_config.disable_linux_uuid, "true");
            CONV_REQ_B("GRUB_DISABLE_RECOVERY=", grub_config.disable_recovery);
            CONV_OPT_B("GRUB_SAVEDEFAULT=", grub_config.savedefault, "true");
            CONV_OPT_B("GRUB_DISABLE_SUBMENU=", grub_config.disable_submenu, "y");
            CONV_OPT_B("GRUB_DISABLE_OS_PROBER=", grub_config.disable_os_prober, "false");
        }
    }
    return std::string{line.data(), line.size()};
}

// empty when absent
auto read_sysfs(const std::string& path) noexcept -> std::string {
    if (std::error_code ec{}; !std::filesystem::exists(path, ec)) {
        return {};
    }
    return std::string{gucc::utils::trim(gucc::file_utils::read_whole_file(path))};
}

// (drive, partition number), as Calamares get_partition_drive
auto partition_drive(std::string_view sysfs, std::string_view devname) noexcept -> std::pair<std::string, std::string> {
    const auto link   = fmt::format(FMT_COMPILE("{}/class/block/{}"), sysfs, devname);
    const auto number = read_sysfs(fmt::format(FMT_COMPILE("{}/partition"), link));
    if (number.empty()) {
        return {std::string{devname}, "0"s};
    }
    std::error_code ec{};
    return {std::filesystem::read_symlink(link, ec).parent_path().filename().string(), number};
}

auto is_mounted_under(const std::vector<gucc::disk::BlockDevice>& devices, std::string_view device, std::string_view root) noexcept -> bool {
    const auto found = std::ranges::find(devices, device, &gucc::disk::BlockDevice::name);
    return found != devices.end() && std::ranges::any_of(found->mountpoints, [root](std::string_view mnt) {
        return gucc::utils::strip_prefix(mnt, root).transform([](std::string_view rest) { return rest.empty() || rest.starts_with('/'); }).value_or(false);
    });
}

void remove_autodetect_hook(std::string_view root_mountpoint) noexcept {
    const auto& initcpio_filename = gucc::utils::target_path(root_mountpoint, "/etc/mkinitcpio.conf"sv);
    auto initcpio                 = gucc::detail::Initcpio{initcpio_filename};
    if (initcpio.remove_hook("autodetect")) {
        spdlog::info("\"autodetect\" hook was removed");
    }
}

}  // namespace

namespace gucc::bootloader {

// TODO(vnepogodin): refactor that with staticmap enum
auto bootloader_from_string(std::string_view name) noexcept -> std::optional<BootloaderType> {
    /* clang-format off */
    if (name == "grub"sv) return BootloaderType::Grub; // NOLINT
    if (name == "systemd-boot"sv) return BootloaderType::SystemdBoot; // NOLINT
    if (name == "refind"sv) return BootloaderType::Refind; // NOLINT
    if (name == "limine"sv) return BootloaderType::Limine; // NOLINT
    /* clang-format on */
    return std::nullopt;
}

// TODO(vnepogodin): refactor that with staticmap enum
auto bootloader_to_string(BootloaderType type) noexcept -> std::string_view {
    switch (type) {
    case BootloaderType::Grub:
        return "grub"sv;
    case BootloaderType::SystemdBoot:
        return "systemd-boot"sv;
    case BootloaderType::Refind:
        return "refind"sv;
    case BootloaderType::Limine:
        return "limine"sv;
    }
    return "unknown"sv;
}

auto gen_grub_config(const GrubConfig& grub_config) noexcept -> std::string {
    return utils::map_lines(GRUB_DEFAULT_CONFIG, [&](std::string_view line) { return parse_grub_line(grub_config, line); });
}

auto install_systemd_boot(const SystemdBootInstallConfig& config) noexcept -> Result<void> {
    // bail out at empty path
    if (config.efi_directory.empty()) {
        spdlog::error("systemd-boot install requested with an empty EFI directory");
        return make_error(ErrorCode::InvalidArgument, "systemd-boot requires a non-empty EFI directory");
    }

    // Install systemd-boot onto EFI
    const auto& bootctl_cmd = fmt::format(FMT_COMPILE("bootctl --path={} install"), config.efi_directory);
    if (auto res = utils::arch_chroot_or_error(bootctl_cmd, config.root_mountpoint, "install systemd-boot"sv); !res) {
        return res;
    }

    const auto& loader_dir = utils::target_path(utils::target_path(config.root_mountpoint, config.efi_directory), "/loader"sv);
    if (auto res = file_utils::create_directories(loader_dir); !res) {
        return res;
    }
    if (auto res = file_utils::write_file(fmt::format(FMT_COMPILE("{}/loader.conf"), loader_dir), gen_systemd_boot_loader_config()); !res) {
        return res;
    }

    // Write /etc/kernel/cmdline
    const auto& cmdline_path  = utils::target_path(config.root_mountpoint, "/etc/kernel/cmdline"sv);
    const auto& cmdline       = fmt::format(FMT_COMPILE("{}\n"), utils::join(config.kernel_params, ' '));
    if (auto res = file_utils::write_file(cmdline_path, cmdline); !res) {
        return res;
    }

    // Generate systemd-boot configuration entries with sdboot-manage
    if (auto res = utils::arch_chroot_or_error("sdboot-manage gen"sv, config.root_mountpoint, "generate systemd-boot entries"sv); !res) {
        return res;
    }

    if (config.is_removable) {
        remove_autodetect_hook(config.root_mountpoint);
    }
    return {};
}

auto gen_systemd_boot_loader_config() noexcept -> std::string_view {
    return "default @saved\ntimeout 5\nconsole-mode max\n"sv;
}

auto write_grub_config(const GrubConfig& grub_config, std::string_view root_mountpoint) noexcept -> Result<void> {
    const auto& grub_config_content = bootloader::gen_grub_config(grub_config);
    const auto& grub_config_path    = utils::target_path(root_mountpoint, "/etc/default/grub"sv);
    return file_utils::write_file(grub_config_path, grub_config_content);
}

auto install_grub(const GrubConfig& grub_config, const GrubInstallConfig& grub_install_config, std::string_view root_mountpoint) noexcept -> Result<void> {
    // bail out at empty path
    if (grub_install_config.is_efi && (!grub_install_config.efi_directory || grub_install_config.efi_directory->empty())) {
        spdlog::error("grub EFI install requested with an empty EFI directory");
        return make_error(ErrorCode::InvalidArgument, "grub (EFI) requires a non-empty EFI directory");
    }

    // Write grub configuration on the system
    if (auto res = bootloader::write_grub_config(grub_config, root_mountpoint); !res) {
        return res;
    }

    // Get grub install cmd
    const auto& grub_install_cmd = [](const GrubInstallConfig& grub_install_config) -> std::string {
        std::string result{};
        if (grub_install_config.is_root_on_zfs) {
            result += "ZPOOL_VDEV_NAME_PATH=YES "sv;
        }
        result += "grub-install --target="sv;
        result += grub_install_config.is_efi ? "x86_64-efi"sv : "i386-pc"sv;

        if (grub_install_config.do_recheck) {
            result += " --recheck";
        }
        if (grub_install_config.is_removable) {
            result += " --removable";
        }
        if (grub_install_config.is_efi && grub_install_config.efi_directory) {
            result += fmt::format(FMT_COMPILE(" --efi-directory={}"), *grub_install_config.efi_directory);
        }
        if (grub_install_config.is_efi && grub_install_config.bootloader_id) {
            result += fmt::format(FMT_COMPILE(" --bootloader-id={}"), *grub_install_config.bootloader_id);
        }

        // in bios/mbr mode
        if (!grub_install_config.is_efi && grub_install_config.device) {
            result += fmt::format(FMT_COMPILE(" {}"), *grub_install_config.device);
        }
        return result;
    }(grub_install_config);

    // Install grub on the system
    if (auto res = utils::arch_chroot_or_error(grub_install_cmd, root_mountpoint, "install grub"sv); !res) {
        return res;
    }

    // Generate grub configuration on the boot partition
    return utils::arch_chroot_or_error("grub-mkconfig -o /boot/grub/grub.cfg"sv, root_mountpoint, "generate grub config"sv);
}

auto gen_refind_config(const std::vector<std::string>& kernel_params) noexcept -> std::string {
    const auto& kernel_params_str = utils::join(kernel_params, ' ');

    std::string refind_config{};
    refind_config += fmt::format(FMT_COMPILE("\"Boot with standard options\"    \"{}\"\n"), kernel_params_str);
    refind_config += fmt::format(FMT_COMPILE("\"Boot to single-user mode\"    \"{}\" single\n"), kernel_params_str);

    return refind_config;
}

auto refind_write_extra_kern_strings(std::string_view file_path, const std::vector<std::string>& extra_kernel_versions) noexcept -> Result<void> {
    const auto& file_content = file_utils::read_whole_file(file_path);
    if (file_content.empty() || extra_kernel_versions.empty()) {
        return make_error(ErrorCode::InvalidArgument, FMT_COMPILE("empty refind config {} or no extra kernel versions"), file_path);
    }

    return file_utils::write_file(file_path, detail::set_refind_extra_kern_strings(file_content, extra_kernel_versions));
}

auto install_refind(const RefindInstallConfig& refind_install_config) noexcept -> Result<void> {
    // bail out at empty path
    if (refind_install_config.boot_mountpoint.empty()) {
        spdlog::error("refind install requested with an empty boot mountpoint");
        return make_error(ErrorCode::InvalidArgument, "refind requires a non-empty boot mountpoint");
    }

    // Get refind install cmd
    const auto& refind_install_cmd = [](auto&& root_path, bool is_removable_drive) -> std::string {
        std::string result = fmt::format(FMT_COMPILE("refind-install --root {}"), root_path);
        if (is_removable_drive) {
            result += " --alldrivers --yes";
        }
        return result;
    }(refind_install_config.root_mountpoint, refind_install_config.is_removable);

    // Install refind on the system
    if (auto res = utils::exec_or_error(refind_install_cmd, "install refind"sv); !res) {
        return res;
    }

    if (refind_install_config.is_removable) {
        remove_autodetect_hook(refind_install_config.root_mountpoint);
    }

    // Generate refind configuration
    const auto& refind_config_content = bootloader::gen_refind_config(refind_install_config.kernel_params);

    // Write generated config to system
    const auto& refind_config_path = utils::target_path(refind_install_config.root_mountpoint, "/boot/refind_linux.conf"sv);
    if (auto res = file_utils::write_file(refind_config_path, refind_config_content); !res) {
        return res;
    }

    // handle extra kernel version strings in {efi boot partition}/EFI/refind/refind.conf
    const auto& extra_refind_config_path = utils::target_path(refind_install_config.boot_mountpoint, "/EFI/refind/refind.conf"sv);
    return bootloader::refind_write_extra_kern_strings(extra_refind_config_path, refind_install_config.extra_kernel_versions);
}

auto gen_limine_entry_config(const std::vector<std::string>& kernel_params, std::optional<std::string_view> esp_path) noexcept -> std::string {
    const auto& kernel_params_str = utils::join(kernel_params, ' ');

    std::string result{};
    if (esp_path) {
        result += fmt::format(FMT_COMPILE("ESP_PATH=\"{}\"\n"), *esp_path);
    }
    result += fmt::format(FMT_COMPILE("KERNEL_CMDLINE[default]=\"{}\"\n"), kernel_params_str);
    result += "BOOT_ORDER=\"*, *lts, *fallback, Snapshots\"\n"sv;

    return result;
}

auto gen_limine_config(const LimineInstallConfig& config, std::string_view machine_id) noexcept -> std::string {
    // entry 2 is the first kernel inside the expanded /+CachyOS
    std::string result{"timeout: 5\ndefault_entry: 2\n"};
    if (config.is_efi) {
        result += "remember_last_entry: yes\n"sv;
    }
    result += fmt::format(FMT_COMPILE("\n{}\n"), LIMINE_THEME);
    // limine-entry-tool files the kernel entries under this machine-id
    if (!machine_id.empty()) {
        result += fmt::format(FMT_COMPILE("comment: machine-id={}\n"), machine_id);
    }
    result += "/+CachyOS\n"sv;
    if (config.chainloads.empty()) {
        return result;
    }

    result += "/+Other systems and bootloaders\n"sv;
    for (const auto& entry : config.chainloads) {
        result += fmt::format(FMT_COMPILE("//{}\n"), entry.name);
        if (config.is_efi) {
            result += fmt::format(FMT_COMPILE("\tprotocol: efi_chainload\n\timage_path: {}\n"), entry.image_path);
            continue;
        }
        result += "\tprotocol: bios_chainload\n"sv;
        if (!entry.drive.empty()) {
            result += fmt::format(FMT_COMPILE("\tdrive: {}\n"), entry.drive);
        }
        result += fmt::format(FMT_COMPILE("\tpartition: {}\n"), entry.partition);
    }
    return result;
}

auto os_prober_chainloads(std::string_view os_prober_output, const std::vector<disk::BlockDevice>& devices,
    bool is_efi, std::string_view target_root, std::string_view sysfs) noexcept -> std::vector<LimineChainload> {
    std::vector<LimineChainload> entries{};
    for (const auto line : utils::make_split_view(os_prober_output)) {
        const auto fields = utils::split_once(utils::trim(line), ':');
        if (!fields) {
            continue;
        }
        const auto [device, rest] = *fields;
        const auto name           = utils::split_once(rest, ':').transform([](auto kv) { return kv.first; }).value_or(rest);
        const auto efi            = utils::split_once(device, '@');
        if (is_efi) {
            if (!efi) {
                continue;
            }
            const auto found = std::ranges::find(devices, efi->first, &disk::BlockDevice::name);
            if (found == devices.end() || !found->partuuid) {
                spdlog::warn("no partuuid for {}, skipping limine entry '{}'", efi->first, name);
                continue;
            }
            entries.emplace_back(LimineChainload{.name = std::string{name}, .image_path = fmt::format(FMT_COMPILE("guid({}):{}"), *found->partuuid, efi->second)});
            continue;
        }
        if (efi || is_mounted_under(devices, device, target_root)) {
            continue;
        }

        auto [drive, partition] = partition_drive(sysfs, utils::strip_prefix(device, "/dev/"sv).value_or(device));
        entries.emplace_back(LimineChainload{
            .name      = std::string{name},
            .drive     = read_sysfs(fmt::format(FMT_COMPILE("{}/block/{}/diskseq"), sysfs, drive)),
            .partition = std::move(partition),
        });
    }
    return entries;
}

auto install_limine(const LimineInstallConfig& limine_install_config) noexcept -> Result<void> {
    // Write limine.conf theme/base config to the boot partition
    const auto& machine_id         = std::string{utils::trim(file_utils::read_whole_file(utils::target_path(limine_install_config.root_mountpoint, "/etc/machine-id"sv)))};
    const auto& limine_config_path = utils::target_path(limine_install_config.boot_mountpoint, "/limine.conf"sv);
    if (auto res = file_utils::write_file(limine_config_path, bootloader::gen_limine_config(limine_install_config, machine_id)); !res) {
        return res;
    }

    // Write /etc/default/limine config
    const auto& limine_entry_config_path = utils::target_path(limine_install_config.root_mountpoint, "/etc/default/limine"sv);
    const auto& limine_config_content    = bootloader::gen_limine_entry_config(
        limine_install_config.kernel_params, limine_install_config.efi_directory);
    if (auto res = file_utils::write_file(limine_entry_config_path, limine_config_content); !res) {
        return res;
    }

    if (limine_install_config.is_efi) {
        // EFI mode: install limine with fallback retry
        spdlog::info("Bootloader: limine (efi)");
        if (!utils::arch_chroot_checked("limine-install"sv, limine_install_config.root_mountpoint)) {
            spdlog::warn("Failed to install limine bootloader, trying fallback option");
            if (auto res = utils::arch_chroot_or_error("limine-install --skip-uefi --fallback"sv, limine_install_config.root_mountpoint, "install limine"sv); !res) {
                return res;
            }

            const auto& fallback_config = fmt::format(FMT_COMPILE("{}\nSKIP_UEFI=yes\nENABLE_LIMINE_FALLBACK=yes\n"), limine_config_content);
            if (auto res = file_utils::write_file(limine_entry_config_path, fallback_config); !res) {
                return res;
            }
        }
    } else {
        // BIOS mode: copy limine-bios.sys and run limine bios-install
        spdlog::info("Bootloader: limine (bios)");
        if (!limine_install_config.bios_device) {
            spdlog::error("BIOS mode requires bios_device to be set");
            return make_error(ErrorCode::InvalidArgument, "BIOS mode requires bios_device to be set");
        }

        // Copy limine-bios.sys to boot partition
        const auto& bios_sys_src = utils::target_path(limine_install_config.root_mountpoint, "/usr/share/limine/limine-bios.sys"sv);
        const auto& bios_sys_dst = utils::target_path(limine_install_config.boot_mountpoint, "/limine-bios.sys"sv);

        if (auto res = file_utils::copy_file(bios_sys_src, bios_sys_dst); !res) {
            return res;
        }

        const auto& bios_install_cmd = fmt::format(FMT_COMPILE("limine bios-install {}"), *limine_install_config.bios_device);
        if (auto res = utils::arch_chroot_or_error(bios_install_cmd, limine_install_config.root_mountpoint, "install limine for bios"sv); !res) {
            return res;
        }
    }

    // kernel entries and images, as Calamares bootloader-post-setup
    return utils::arch_chroot_or_error("limine-update"sv, limine_install_config.root_mountpoint, "update limine entries"sv);
}

auto clear_bios_boot(std::string_view device) noexcept -> Result<void> {
    return utils::exec_or_error({"/usr/bin/dd"s, "if=/dev/zero"s, fmt::format(FMT_COMPILE("of={}"), device), "seek=1"s, "count=2047"s}, "clear bios boot"sv);
}

}  // namespace gucc::bootloader

namespace gucc::bootloader::detail {

auto set_refind_extra_kern_strings(std::string_view content, const std::vector<std::string>& extra_kernel_versions) noexcept -> std::string {
    static constexpr auto KEY = "extra_kernel_version_strings"sv;
    return conf::set_directive(content, KEY, fmt::format(FMT_COMPILE("{} {}"), KEY, fmt::join(extra_kernel_versions, ",")), conf::KeyStyle::Word);
}

}  // namespace gucc::bootloader::detail
