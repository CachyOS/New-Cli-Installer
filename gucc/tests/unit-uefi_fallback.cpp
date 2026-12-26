#include "doctest_compatibility.h"
#include "test_temp_root.hpp"

#include "gucc/bootloader.hpp"
#include "gucc/logger.hpp"
#include "gucc/testing/command_stub.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

namespace fs = std::filesystem;
using namespace std::string_literals;
using namespace std::string_view_literals;

using gucc::tests::TempRoot;
using gucc::utils::testing::ScopedCommandStub;

TEST_CASE("bootloader without writable UEFI variables")
{
    auto sink   = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    auto logger = std::make_shared<spdlog::logger>("default", sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);

    const TempRoot temp_root;
    const auto root = temp_root.path().string();
    fs::create_directories(temp_root.path() / "etc" / "default");
    fs::create_directories(temp_root.path() / "etc" / "kernel");

    SECTION("systemd-boot")
    {
        const auto install = "bootctl --path=/boot install"s;
        const auto retry   = install + " --variables=no";
        const auto gen     = "sdboot-manage gen"s;
        const gucc::bootloader::SystemdBootInstallConfig config{
            .is_removable    = false,
            .root_mountpoint = root,
            .efi_directory   = "/boot",
            .kernel_params   = {"quiet"s},
        };

        SECTION("no error")
        {
            ScopedCommandStub stub;
            stub.on_exact(install, {.exit_code = 0}).on_exact(gen, {.exit_code = 0});
            REQUIRE(gucc::bootloader::install_systemd_boot(config));
            CHECK_EQ(stub.command_lines(), std::vector{install, gen});
        }
        SECTION("variables can't be written")
        {
            ScopedCommandStub stub;
            stub.on_exact(install, {.exit_code = 1}).on_exact(retry, {.exit_code = 0}).on_exact(gen, {.exit_code = 0});
            REQUIRE(gucc::bootloader::install_systemd_boot(config));
            CHECK_EQ(stub.command_lines(), std::vector{install, retry, gen});
        }
        SECTION("another error")
        {
            ScopedCommandStub stub;
            stub.on_prefix("bootctl"s, {.exit_code = 1});
            REQUIRE_FALSE(gucc::bootloader::install_systemd_boot(config));
            CHECK_EQ(stub.command_lines(), std::vector{install, retry});
        }
    }
    SECTION("grub")
    {
        const auto install  = "grub-install --target=x86_64-efi --efi-directory=/boot --bootloader-id=cachyos"s;
        const auto retry    = install + " --no-nvram";
        const auto mkconfig = "grub-mkconfig -o /boot/grub/grub.cfg"s;
        const gucc::bootloader::GrubConfig grub_config{};
        gucc::bootloader::GrubInstallConfig config{};
        config.is_efi        = true;
        config.efi_directory = "/boot"s;
        config.bootloader_id = "cachyos"s;

        SECTION("no error")
        {
            ScopedCommandStub stub;
            stub.on_exact(install, {.exit_code = 0}).on_exact(mkconfig, {.exit_code = 0});
            REQUIRE(gucc::bootloader::install_grub(grub_config, config, root));
            CHECK_EQ(stub.command_lines(), std::vector{install, mkconfig});
        }
        SECTION("variables can't be written")
        {
            ScopedCommandStub stub;
            stub.on_exact(install, {.exit_code = 1}).on_exact(retry, {.exit_code = 0}).on_exact(mkconfig, {.exit_code = 0});
            REQUIRE(gucc::bootloader::install_grub(grub_config, config, root));
            CHECK_EQ(stub.command_lines(), std::vector{install, retry, mkconfig});
        }
        SECTION("another error")
        {
            ScopedCommandStub stub;
            stub.on_prefix("grub-install"s, {.exit_code = 1});
            REQUIRE_FALSE(gucc::bootloader::install_grub(grub_config, config, root));
            CHECK_EQ(stub.command_lines(), std::vector{install, retry});
        }
        SECTION("no second try on BIOS")
        {
            config.is_efi = false;
            config.device = "/dev/sda"s;
            ScopedCommandStub stub;
            stub.on_prefix("grub-install"s, {.exit_code = 1});
            REQUIRE_FALSE(gucc::bootloader::install_grub(grub_config, config, root));
            CHECK_EQ(stub.command_lines(), std::vector{"grub-install --target=i386-pc /dev/sda"s});
        }
    }
}
