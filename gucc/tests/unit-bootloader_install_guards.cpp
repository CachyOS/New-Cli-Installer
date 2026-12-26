#include "doctest_compatibility.h"

#include "gucc/bootloader.hpp"
#include "gucc/error.hpp"
#include "gucc/logger.hpp"
#include "gucc/process.hpp"
#include "gucc/testing/command_stub.hpp"

#include <string>
#include <string_view>

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

using gucc::utils::testing::ScopedCommandStub;

using namespace std::string_literals;
using namespace std::string_view_literals;

TEST_CASE("bootloader empty efi path")
{
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) {
        // noop
    });
    auto logger = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);

    gucc::utils::default_runner().set_dry_run(true);

    SECTION("systemd-boot")
    {
        const gucc::bootloader::SystemdBootInstallConfig config{
            .is_removable    = false,
            .root_mountpoint = "/mnt",
            .efi_directory   = "",
        };
        const auto res = gucc::bootloader::install_systemd_boot(config);
        REQUIRE(!res);
        REQUIRE_EQ(res.error().code, gucc::ErrorCode::InvalidArgument);
    }
    SECTION("grub (EFI) with unset efi_directory")
    {
        const gucc::bootloader::GrubConfig grub_config{};
        gucc::bootloader::GrubInstallConfig install_config{};
        install_config.is_efi        = true;
        install_config.efi_directory = std::nullopt;

        const auto res = gucc::bootloader::install_grub(grub_config, install_config, "/mnt");
        REQUIRE(!res);
        REQUIRE_EQ(res.error().code, gucc::ErrorCode::InvalidArgument);
    }
    SECTION("grub (EFI) with empty efi_directory")
    {
        const gucc::bootloader::GrubConfig grub_config{};
        gucc::bootloader::GrubInstallConfig install_config{};
        install_config.is_efi        = true;
        install_config.efi_directory = "";

        const auto res = gucc::bootloader::install_grub(grub_config, install_config, "/mnt");
        REQUIRE(!res);
        REQUIRE_EQ(res.error().code, gucc::ErrorCode::InvalidArgument);
    }
    SECTION("refind")
    {
        const gucc::bootloader::RefindInstallConfig config{
            .is_removable          = false,
            .root_mountpoint       = "/mnt",
            .boot_mountpoint       = "",
            .extra_kernel_versions = {},
            .kernel_params         = {},
        };
        const auto res = gucc::bootloader::install_refind(config);
        REQUIRE(!res);
        REQUIRE_EQ(res.error().code, gucc::ErrorCode::InvalidArgument);
    }
}

TEST_CASE("clear bios boot")
{
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) {
        // noop
    });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);

    // the other test case turns it on
    gucc::utils::default_runner().set_dry_run(false);

    static constexpr auto DD_CMD = "/usr/bin/dd "sv;
    ScopedCommandStub stub;
    const auto add_disk = [&stub](std::string_view pttype, std::string_view starts) {
        stub.on_prefix("lsblk -d "s, {.output = R"({"blockdevices":[{"name":"/dev/sda","type":"disk","pttype":)"s + std::string{pttype} + "}]}"s})
            .on_prefix("/usr/bin/lsblk -nro START"s, {.output = std::string{starts}})
            .on_prefix(std::string{DD_CMD}, {});
    };

    SECTION("mbr: up to the usual first partition")
    {
        add_disk(R"("dos")"sv, "\n2048\n616448\n"sv);
        REQUIRE(gucc::bootloader::clear_bios_boot("/dev/sda"sv));
        CHECK_EQ(stub.command_lines().back(), "/usr/bin/dd if=/dev/zero of=/dev/sda seek=1 count=2047"sv);
    }
    SECTION("mbr: not into a partition that starts earlier")
    {
        add_disk(R"("dos")"sv, "\n616448\n63\n"sv);
        REQUIRE(gucc::bootloader::clear_bios_boot("/dev/sda"sv));
        CHECK_EQ(stub.command_lines().back(), "/usr/bin/dd if=/dev/zero of=/dev/sda seek=1 count=62"sv);
    }
    SECTION("gpt: the partition table is kept")
    {
        add_disk(R"("gpt")"sv, "\n2048\n"sv);
        REQUIRE(gucc::bootloader::clear_bios_boot("/dev/sda"sv));
        CHECK_EQ(stub.count_prefix(DD_CMD), 0);
    }
    SECTION("unknown partition table")
    {
        add_disk("null"sv, ""sv);
        REQUIRE(gucc::bootloader::clear_bios_boot("/dev/sda"sv));
        CHECK_EQ(stub.count_prefix(DD_CMD), 0);
    }
}
