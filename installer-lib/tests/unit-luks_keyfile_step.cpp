#include "doctest_compatibility.h"

#include "cachyos/steps.hpp"

// import gucc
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

using gucc::utils::testing::ScopedCommandStub;

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace fs       = std::filesystem;
namespace strategy = cachyos::installer::partition_strategy;

namespace {

void install_noop_logger() {
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);
}

auto luks_root_mount(bool luks) -> cachyos::installer::StagedMount {
    cachyos::installer::StagedMount mount{};
    mount.device           = "/dev/sda2"s;
    mount.mountpoint       = "/"s;
    mount.fstype           = "btrfs"s;
    mount.luks             = luks;
    mount.luks_passphrase  = "secret"s;
    mount.luks_mapper_name = "cryptroot"s;
    return mount;
}

}  // namespace

TEST_CASE("luks_keyfile step")
{
    install_noop_logger();

    const auto root = fs::temp_directory_path() / "cachyos-luks-keyfile-step";
    fs::remove_all(root);
    fs::create_directories(root / "etc");
    REQUIRE(gucc::file_utils::write_file((root / "etc/mkinitcpio.conf").string(), "MODULES=()\nBINARIES=()\nFILES=()\nHOOKS=(base udev)\n"sv));
    // an existing keyfile skips dd
    REQUIRE(gucc::file_utils::write_file((root / "crypto_keyfile.bin").string(), "key"sv));

    cachyos::installer::InstallContext ctx{};
    ctx.mountpoint       = root.string();
    ctx.partition_schema = {gucc::fs::Partition{.fstype = "btrfs"s, .mountpoint = "/"s, .device = "/dev/mapper/cryptroot"s, .luks_uuid = "1234"s}};
    ctx.strategy         = strategy::EditLayout{.device = "/dev/sda"s, .ops = {}, .mounts = {luks_root_mount(true)}, .btrfs_subvolumes = {}};

    ScopedCommandStub stub;
    stub.on_prefix("cryptsetup ", {});

    SECTION("encrypted root from partition edits gets the keyfile")
    {
        REQUIRE(cachyos::installer::steps::luks_keyfile(ctx));
        CHECK(ctx.crypto.is_fde);

        const auto calls = stub.calls();
        REQUIRE_EQ(calls.size(), 1);
        CHECK_EQ(calls[0].command_line, "cryptsetup -q  luksAddKey /dev/disk/by-uuid/1234 " + (root / "crypto_keyfile.bin").string());
        CHECK_EQ(calls[0].input, "secret\n"sv);
        CHECK(gucc::file_utils::read_whole_file((root / "etc/mkinitcpio.conf").string()).contains("/crypto_keyfile.bin"));
    }
    SECTION("a separate /boot needs no keyfile")
    {
        ctx.partition_schema.push_back(gucc::fs::Partition{.fstype = "ext4"s, .mountpoint = "/boot"s, .device = "/dev/sda1"s});

        REQUIRE(cachyos::installer::steps::luks_keyfile(ctx));
        CHECK_FALSE(ctx.crypto.is_fde);
        CHECK(stub.calls().empty());
    }
    SECTION("an unencrypted root is left alone")
    {
        ctx.strategy = strategy::EditLayout{.device = "/dev/sda"s, .ops = {}, .mounts = {luks_root_mount(false)}, .btrfs_subvolumes = {}};

        REQUIRE(cachyos::installer::steps::luks_keyfile(ctx));
        CHECK(stub.calls().empty());
    }
    SECTION("create layout keeps its passphrase")
    {
        ctx.strategy = strategy::CreateLayout{.device = "/dev/sda"s, .partitions = {}, .btrfs_subvolumes = {}, .zfs_setup = {}, .luks_passphrase = "other"s};

        REQUIRE(cachyos::installer::steps::luks_keyfile(ctx));
        const auto calls = stub.calls();
        REQUIRE_EQ(calls.size(), 1);
        CHECK_EQ(calls[0].input, "other\n"sv);
    }

    fs::remove_all(root);
}
