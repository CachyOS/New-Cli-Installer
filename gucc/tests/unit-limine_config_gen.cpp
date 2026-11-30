#include "doctest_compatibility.h"

#include "gucc/bootloader.hpp"
#include "gucc/kernel_params.hpp"
#include "gucc/logger.hpp"

#include <string>
#include <string_view>
#include <vector>

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

using namespace std::string_literals;
using namespace std::string_view_literals;

static constexpr auto LIMINE_CONFIG_TEST = R"(KERNEL_CMDLINE[default]="quiet splash rw root=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f"
BOOT_ORDER="*, *lts, *fallback, Snapshots"
)"sv;
static constexpr auto LIMINE_CONFIG_SUBVOL_TEST = R"(ESP_PATH="/boot/efi"
KERNEL_CMDLINE[default]="quiet splash rw rootflags=subvol=/@ root=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f"
BOOT_ORDER="*, *lts, *fallback, Snapshots"
)"sv;
static constexpr auto LIMINE_CONFIG_SWAP_TEST = R"(KERNEL_CMDLINE[default]="quiet splash rw root=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f resume=UUID=59848b1b-c6be-48f4-b3e1-48179ea72dec"
BOOT_ORDER="*, *lts, *fallback, Snapshots"
)"sv;
static constexpr auto LIMINE_CONFIG_LUKS_TEST = R"(KERNEL_CMDLINE[default]="quiet splash rw cryptdevice=UUID=00e1b836-81b6-433f-83ca-0fd373e3cd50:luks_device root=/dev/mapper/luks_device"
BOOT_ORDER="*, *lts, *fallback, Snapshots"
)"sv;
static constexpr auto LIMINE_CONFIG_LUKS_SWAP_TEST = R"(KERNEL_CMDLINE[default]="quiet splash rw cryptdevice=UUID=00e1b836-81b6-433f-83ca-0fd373e3cd50:luks_device root=/dev/mapper/luks_device resume=/dev/mapper/luks_swap_device"
BOOT_ORDER="*, *lts, *fallback, Snapshots"
)"sv;
static constexpr auto LIMINE_CONFIG_ZFS_TEST = R"(KERNEL_CMDLINE[default]="quiet splash rw root=ZFS=zpcachyos/ROOT root=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f"
BOOT_ORDER="*, *lts, *fallback, Snapshots"
)"sv;
static constexpr auto LIMINE_CONFIG_LUKS_SUBVOL_TEST = R"(KERNEL_CMDLINE[default]="quiet splash rw rootflags=subvol=/@ cryptdevice=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f:luks-6bdb3301-8efb-4b84-b0b7-4caeef26fd6f root=/dev/mapper/luks-6bdb3301-8efb-4b84-b0b7-4caeef26fd6f"
BOOT_ORDER="*, *lts, *fallback, Snapshots"
)"sv;


TEST_CASE("limine config gen test")
{
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) {
        // noop
    });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);

    SECTION("btrfs with subvolumes")
    {
        const std::vector<std::string> kernel_params{
            "quiet", "splash", "rw", "rootflags=subvol=/@", "root=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f"};

        const auto& limine_config_text = gucc::bootloader::gen_limine_entry_config(kernel_params, "/boot/efi"sv);
        REQUIRE_EQ(limine_config_text, LIMINE_CONFIG_SUBVOL_TEST);
    }
    SECTION("basic xfs")
    {
        const std::vector<std::string> kernel_params{
            "quiet", "splash", "rw", "root=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f"};
        const auto& limine_config_text = gucc::bootloader::gen_limine_entry_config(kernel_params);
        REQUIRE_EQ(limine_config_text, LIMINE_CONFIG_TEST);
    }
    SECTION("swap xfs")
    {
        const std::vector<std::string> kernel_params{
            "quiet", "splash", "rw", "root=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f", "resume=UUID=59848b1b-c6be-48f4-b3e1-48179ea72dec"};
        const auto& limine_config_text = gucc::bootloader::gen_limine_entry_config(kernel_params);
        REQUIRE_EQ(limine_config_text, LIMINE_CONFIG_SWAP_TEST);
    }
    SECTION("luks xfs")
    {
        const std::vector<std::string> kernel_params{
            "quiet", "splash", "rw", "cryptdevice=UUID=00e1b836-81b6-433f-83ca-0fd373e3cd50:luks_device", "root=/dev/mapper/luks_device"};
        const auto& limine_config_text = gucc::bootloader::gen_limine_entry_config(kernel_params);
        REQUIRE_EQ(limine_config_text, LIMINE_CONFIG_LUKS_TEST);
    }
    SECTION("luks swap xfs")
    {
        const std::vector<std::string> kernel_params{
            "quiet", "splash", "rw", "cryptdevice=UUID=00e1b836-81b6-433f-83ca-0fd373e3cd50:luks_device", "root=/dev/mapper/luks_device", "resume=/dev/mapper/luks_swap_device"};
        const auto& limine_config_text = gucc::bootloader::gen_limine_entry_config(kernel_params);
        REQUIRE_EQ(limine_config_text, LIMINE_CONFIG_LUKS_SWAP_TEST);
    }
    SECTION("valid zfs")
    {
        const std::vector<std::string> kernel_params{
            "quiet", "splash", "rw", "root=ZFS=zpcachyos/ROOT", "root=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f"};
        const auto& limine_config_text = gucc::bootloader::gen_limine_entry_config(kernel_params);
        REQUIRE_EQ(limine_config_text, LIMINE_CONFIG_ZFS_TEST);
    }
    SECTION("luks btrfs with subvolumes")
    {
        const std::vector<std::string> kernel_params{
            "quiet", "splash", "rw", "rootflags=subvol=/@", "cryptdevice=UUID=6bdb3301-8efb-4b84-b0b7-4caeef26fd6f:luks-6bdb3301-8efb-4b84-b0b7-4caeef26fd6f", "root=/dev/mapper/luks-6bdb3301-8efb-4b84-b0b7-4caeef26fd6f"};
        const auto& limine_config_text = gucc::bootloader::gen_limine_entry_config(kernel_params);
        REQUIRE_EQ(limine_config_text, LIMINE_CONFIG_LUKS_SUBVOL_TEST);
    }
}

static constexpr auto LIMINE_CONF_EFI_THEME_TEST = R"(timeout: 5
default_entry: 2
remember_last_entry: yes

# CachyOS Limine theme
# Author: diegons490 (https://github.com/diegons490/cachyos-limine-theme)
term_palette: 1e1e2e;f38ba8;a6e3a1;f9e2af;89b4fa;f5c2e7;94e2d5;cdd6f4
term_palette_bright: 585b70;f38ba8;a6e3a1;f9e2af;89b4fa;f5c2e7;94e2d5;cdd6f4
term_background: ffffffff
term_foreground: cdd6f4
term_background_bright: ffffffff
term_foreground_bright: cdd6f4
interface_branding:
wallpaper: boot():/limine-splash.png

comment: machine-id=0123456789abcdef0123456789abcdef
/+CachyOS
)"sv;
static constexpr auto LIMINE_CONF_BIOS_PLAIN_TEST = R"(timeout: 5
default_entry: 2
interface_rotation: 270

comment: machine-id=0123456789abcdef0123456789abcdef
/+CachyOS
)"sv;
static constexpr auto LIMINE_CONF_OTHER_ENTRIES_TEST = "timeout: 5\n"
                                                       "default_entry: 2\n"
                                                       "remember_last_entry: yes\n"
                                                       "\n"
                                                       "comment: machine-id=0123456789abcdef0123456789abcdef\n"
                                                       "/+CachyOS\n"
                                                       "/+Other systems and bootloaders\n"
                                                       "//Windows Boot Manager\n"
                                                       "\tprotocol: efi_chainload\n"
                                                       "\timage_path: guid(9c2b5630-6073-4c61-9e74-9fe108ff5ef6):/EFI/Microsoft/Boot/bootmgfw.efi\n"
                                                       "//Windows 10\n"
                                                       "\tprotocol: bios_chainload\n"
                                                       "\tmbr_id: a1b2c3d4\n"
                                                       "\tpartition: 1\n"
                                                       "//Arch Linux\n"
                                                       "\tprotocol: bios_chainload\n"
                                                       "\tgpt_uuid: a30be946-d9cf-4883-b083-a8a559141184\n"
                                                       "\tpartition: 3\n"sv;

TEST_CASE("limine.conf gen test")
{
    static constexpr auto kMachineId = "0123456789abcdef0123456789abcdef"sv;

    SECTION("efi with wallpaper")
    {
        gucc::bootloader::LimineInstallConfig config{};
        config.os_name = "CachyOS"s;
        REQUIRE_EQ(gucc::bootloader::gen_limine_config(config, kMachineId, "limine-splash.png"sv), LIMINE_CONF_EFI_THEME_TEST);
    }
    SECTION("bios without wallpaper, rotated")
    {
        gucc::bootloader::LimineInstallConfig config{};
        config.is_efi             = false;
        config.os_name            = "CachyOS"s;
        config.interface_rotation = gucc::display::Rotation::Degrees270;
        REQUIRE_EQ(gucc::bootloader::gen_limine_config(config, kMachineId, std::nullopt), LIMINE_CONF_BIOS_PLAIN_TEST);
    }
    SECTION("other systems")
    {
        using gucc::bootloader::LimineBiosChainload;
        using gucc::bootloader::LimineEfiChainload;

        gucc::bootloader::LimineInstallConfig config{};
        config.os_name       = "CachyOS"s;
        config.other_entries = {
            LimineEfiChainload{.name = "Windows Boot Manager"s, .partuuid = "9c2b5630-6073-4c61-9e74-9fe108ff5ef6"s, .efi_path = "/EFI/Microsoft/Boot/bootmgfw.efi"s},
            LimineBiosChainload{.name = "Windows 10"s, .disk_id = "a1b2c3d4"s, .is_gpt = false, .partition = 1},
            LimineBiosChainload{.name = "Arch Linux"s, .disk_id = "a30be946-d9cf-4883-b083-a8a559141184"s, .is_gpt = true, .partition = 3},
        };
        REQUIRE_EQ(gucc::bootloader::gen_limine_config(config, kMachineId, std::nullopt), LIMINE_CONF_OTHER_ENTRIES_TEST);
    }
}
