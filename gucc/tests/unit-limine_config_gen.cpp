#include "doctest_compatibility.h"
#include "test_temp_root.hpp"

#include "gucc/block_devices.hpp"
#include "gucc/bootloader.hpp"
#include "gucc/kernel_params.hpp"
#include "gucc/logger.hpp"

#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/format.h>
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

TEST_CASE("limine.conf gen test")
{
    static constexpr auto kTheme = R"(# CachyOS Limine theme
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

    SECTION("efi remembers the last entry")
    {
        const gucc::bootloader::LimineInstallConfig config{.is_efi = true};
        const auto expected = fmt::format("timeout: 5\ndefault_entry: 2\nremember_last_entry: yes\n\n{}\ncomment: machine-id=0123abcd\n/+CachyOS\n", kTheme);
        REQUIRE_EQ(gucc::bootloader::gen_limine_config(config, "0123abcd"sv), expected);
    }
    SECTION("bios without machine-id")
    {
        const gucc::bootloader::LimineInstallConfig config{.is_efi = false};
        const auto expected = fmt::format("timeout: 5\ndefault_entry: 2\n\n{}\n/+CachyOS\n", kTheme);
        REQUIRE_EQ(gucc::bootloader::gen_limine_config(config, ""sv), expected);
    }
    SECTION("efi chainload entries")
    {
        const gucc::bootloader::LimineInstallConfig config{
            .is_efi     = true,
            .chainloads = {{.name = "Windows Boot Manager", .image_path = "guid(1234-abcd):/EFI/Microsoft/Boot/bootmgfw.efi"}},
        };
        const auto text = gucc::bootloader::gen_limine_config(config, "id"sv);
        REQUIRE(text.ends_with("/+CachyOS\n/+Other systems and bootloaders\n//Windows Boot Manager\n\tprotocol: efi_chainload\n\timage_path: guid(1234-abcd):/EFI/Microsoft/Boot/bootmgfw.efi\n"sv));
    }
    SECTION("bios chainload entries")
    {
        const gucc::bootloader::LimineInstallConfig config{
            .is_efi     = false,
            .chainloads = {{.name = "Arch Linux", .drive = "7", .partition = "2"}, {.name = "Windows", .partition = "0"}},
        };
        const auto text = gucc::bootloader::gen_limine_config(config, "id"sv);
        REQUIRE(text.ends_with("/+Other systems and bootloaders\n//Arch Linux\n\tprotocol: bios_chainload\n\tdrive: 7\n\tpartition: 2\n//Windows\n\tprotocol: bios_chainload\n\tpartition: 0\n"sv));
    }
}

TEST_CASE("os-prober limine chainloads")
{
    namespace fs = std::filesystem;
    const gucc::tests::TempRoot sysfs{"gucc-sysfs"};
    fs::create_directories(sysfs.path() / "devices/pci0/block/sda/sda2");
    fs::create_directories(sysfs.path() / "class/block");
    fs::create_directories(sysfs.path() / "block/sda");
    std::ofstream{sysfs.path() / "devices/pci0/block/sda/sda2/partition"} << "2\n";
    std::ofstream{sysfs.path() / "block/sda/diskseq"} << "7\n";
    fs::create_directory_symlink("../../devices/pci0/block/sda/sda2", sysfs.path() / "class/block/sda2");

    // not an aggregate
    const auto make_device = [](std::string name, std::vector<std::string> mountpoints, std::optional<std::string> partuuid) {
        gucc::disk::BlockDevice device{};
        device.name        = std::move(name);
        device.mountpoints = std::move(mountpoints);
        device.partuuid    = std::move(partuuid);
        return device;
    };
    const std::vector devices{
        make_device("/dev/nvme0n1p1"s, {"/mnt/boot"s}, "1234-abcd"s),
        make_device("/dev/sda2"s, {}, std::nullopt),
        make_device("/dev/sda3"s, {"/mnt"s}, std::nullopt),
    };
    static constexpr auto kOutput = "/dev/nvme0n1p1@/EFI/Microsoft/Boot/bootmgfw.efi:Windows Boot Manager:Windows:efi\n"
                                    "/dev/sdc1@/EFI/other/grubx64.efi:Unknown ESP:Other:efi\n"
                                    "/dev/sda2:Arch Linux:Arch:linux\n"
                                    "/dev/sda3:CachyOS:CachyOS:linux\n"
                                    "/dev/sdb:Windows 7:Windows:chain\n"sv;

    SECTION("efi keeps the shared esp and drops unknown partuuids")
    {
        const auto entries = gucc::bootloader::os_prober_chainloads(kOutput, devices, true, "/mnt"sv, sysfs.path().native());
        const std::vector<gucc::bootloader::LimineChainload> expected{
            {.name = "Windows Boot Manager", .image_path = "guid(1234-abcd):/EFI/Microsoft/Boot/bootmgfw.efi"},
        };
        REQUIRE_EQ(entries, expected);
    }
    SECTION("bios resolves drive and partition, skips the target")
    {
        const auto entries = gucc::bootloader::os_prober_chainloads(kOutput, devices, false, "/mnt"sv, sysfs.path().native());
        const std::vector<gucc::bootloader::LimineChainload> expected{
            {.name = "Arch Linux", .drive = "7", .partition = "2"},
            {.name = "Windows 7", .partition = "0"},
        };
        REQUIRE_EQ(entries, expected);
    }
    SECTION("empty output")
    {
        REQUIRE(gucc::bootloader::os_prober_chainloads(""sv, devices, true, "/mnt"sv, sysfs.path().native()).empty());
    }
}
