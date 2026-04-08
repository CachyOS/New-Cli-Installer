#include "doctest_compatibility.h"
#include "test_temp_root.hpp"

#include "gucc/bootloader.hpp"
#include "gucc/file_utils.hpp"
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

using gucc::utils::testing::ScopedCommandStub;

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

void install_noop_logger() {
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);
}

auto accept_all() -> ScopedCommandStub::Predicate {
    return [](const gucc::utils::InterceptedCommand&) { return true; };
}

}  // namespace

TEST_CASE("systemd-boot install writes loader.conf")
{
    install_noop_logger();
    const gucc::tests::TempRoot root{"gucc-sdboot"};
    fs::create_directories(root.path() / "etc/kernel");

    ScopedCommandStub stub;
    stub.on(accept_all(), {});

    const gucc::bootloader::SystemdBootInstallConfig config{
        .root_mountpoint = root.path().string(),
        .efi_directory   = "/boot",
        .kernel_params   = {"quiet"s, "rw"s},
    };
    REQUIRE(gucc::bootloader::install_systemd_boot(config));

    CHECK_EQ(gucc::file_utils::read_whole_file((root.path() / "boot/loader/loader.conf").string()), "default @saved\ntimeout 5\nconsole-mode max\n"sv);
    CHECK_EQ(stub.command_lines(), std::vector<std::string>{"bootctl --path=/boot install", "sdboot-manage gen"});
}

TEST_CASE("limine install")
{
    install_noop_logger();
    const gucc::tests::TempRoot root{"gucc-limine"};
    fs::create_directories(root.path() / "etc/default");
    fs::create_directories(root.path() / "boot");
    REQUIRE(gucc::file_utils::write_file((root.path() / "etc/machine-id").string(), "0123abcd\n"sv));

    ScopedCommandStub stub;
    stub.on(accept_all(), {});

    const gucc::bootloader::LimineInstallConfig config{
        .is_efi          = true,
        .root_mountpoint = root.path().string(),
        .boot_mountpoint = (root.path() / "boot").string(),
        .kernel_params   = {"quiet"s, "rw"s},
        .efi_directory   = "/boot",
        .chainloads      = {{.name = "Windows Boot Manager", .image_path = "guid(1234):/EFI/Microsoft/Boot/bootmgfw.efi"}},
    };
    REQUIRE(gucc::bootloader::install_limine(config));

    CHECK_EQ(gucc::file_utils::read_whole_file((root.path() / "boot/limine.conf").string()), gucc::bootloader::gen_limine_config(config, "0123abcd"sv));
    CHECK_EQ(gucc::file_utils::read_whole_file((root.path() / "etc/default/limine").string()), gucc::bootloader::gen_limine_entry_config(config.kernel_params, "/boot"sv));
    // limine-update regenerates the entries last
    CHECK_EQ(stub.command_lines(), std::vector<std::string>{"limine-install", "limine-update"});
}
