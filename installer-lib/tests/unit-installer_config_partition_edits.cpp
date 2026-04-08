#include "doctest_compatibility.h"

#include "cachyos/headless_plan.hpp"
#include "cachyos/installer_config.hpp"

// import gucc
#include "gucc/file_utils.hpp"
#include "gucc/logger.hpp"
#include "gucc/testing/command_stub.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

using namespace std::string_literals;
using namespace std::string_view_literals;

using cachyos::installer::headless_strategy_from_config;
using cachyos::installer::parse_installer_config;
using Kind         = cachyos::installer::PartitionOp::Kind;
namespace strategy = cachyos::installer::partition_strategy;

namespace {

void install_noop_logger() {
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);
}

[[nodiscard]] auto with_edits(std::string_view extra) -> std::string {
    return fmt::format(R"({{
        "menus": 1,
        "headless_mode": true,
        "device": "/dev/sda",
        "fs_name": "ext4",
        "user_name": "admin",
        "user_pass": "xxxx",
        "desktop": "kde",
        "partition_edits": {{
            "ops": [{{"op": "create", "start_bytes": 1048576, "end_bytes": 10737418239}}],
            "mounts": [
                {{"device": "/dev/sda1", "mountpoint": "/boot/efi", "esp": true}},
                {{"device": "/dev/sda2", "mountpoint": "/", "format": true}}
            ]
        }}{}
    }})",
        extra);
}

[[nodiscard]] auto strategy_errors(const cachyos::installer::InstallerConfig& cfg) -> std::string {
    const auto res = headless_strategy_from_config(cfg, true);
    REQUIRE_FALSE(res);
    return fmt::format("{}", fmt::join(res.error(), "\n"));
}

}  // namespace

TEST_CASE("partition_edits config")
{
    install_noop_logger();

    SECTION("the alongside example maps to an EditLayout")
    {
        const auto cfg = parse_installer_config(gucc::file_utils::read_whole_file("examples/desktop-alongside.json"sv));
        REQUIRE_MESSAGE(cfg, cfg.error());
        REQUIRE(cfg->partition_edits);
        CHECK(cachyos::installer::validate_headless_config(*cfg));
        CHECK_FALSE(cfg->root_pass);
        CHECK_EQ(cfg->additional_packages, std::vector{"vlc"s});

        const auto& ops = cfg->partition_edits->ops;
        REQUIRE_EQ(ops.size(), 2U);
        CHECK_EQ(ops[0].kind, Kind::Resize);
        CHECK_EQ(ops[0].number, 3U);
        CHECK_EQ(ops[0].end_bytes, 214871048191U);
        CHECK_EQ(ops[0].size_bytes, 214748364800U);
        CHECK_EQ(ops[0].fstype, "ntfs"s);
        CHECK_EQ(ops[1].kind, Kind::Create);
        CHECK_EQ(ops[1].start_bytes, 214871048192U);

        const auto planned = headless_strategy_from_config(*cfg, true);
        REQUIRE_MESSAGE(planned, fmt::format("{}", fmt::join(planned.error(), "; ")));
        const auto* layout = std::get_if<strategy::EditLayout>(&*planned);
        REQUIRE(layout != nullptr);
        CHECK_EQ(layout->device, "/dev/nvme0n1"s);
        CHECK_EQ(layout->ops.size(), 2U);
        REQUIRE_EQ(layout->mounts.size(), 2U);
        CHECK(layout->mounts[0].is_esp);
        // '/' inherits fs_name and the btrfs default options
        CHECK_EQ(layout->mounts[1].fstype, "btrfs"s);
        CHECK(layout->mounts[1].mount_opts.starts_with("defaults,noatime,compress=zstd"sv));
        CHECK(layout->mounts[1].format_requested);
        REQUIRE(layout->btrfs_subvolumes);
        CHECK_FALSE(layout->btrfs_subvolumes->empty());
    }
    SECTION("every op kind and mount field")
    {
        const auto cfg = parse_installer_config(R"({
            "menus": 1,
            "device": "/dev/sda",
            "partition_edits": {
                "ops": [
                    {"op": "new_table", "table_type": "gpt"},
                    {"op": "create", "start_bytes": 1048576, "end_bytes": 1074790399, "fs_name": "vfat", "label": "EFI", "flags": ["boot", "esp"]},
                    {"op": "delete", "number": 5},
                    {"op": "format", "number": 2, "fs_name": "xfs", "label": "data"},
                    {"op": "set_flag", "number": 1, "flag": "esp", "state": false},
                    {"op": "set_label", "number": 2, "fs_name": "xfs", "label": "home"}
                ],
                "mounts": [
                    {"device": "/dev/sda2", "mountpoint": "/", "fs_name": "ext4", "format": true, "mount_opts": "noatime",
                     "luks_passphrase": "pw", "luks_version": "luks1"},
                    {"device": "/dev/sda3", "mountpoint": "/home", "fs_name": "xfs", "luks_passphrase": "pw", "luks_mapper": "crypthome"}
                ]
            }
        })"sv);
        REQUIRE_MESSAGE(cfg, cfg.error());
        const auto& ops = cfg->partition_edits->ops;
        REQUIRE_EQ(ops.size(), 6U);
        CHECK_EQ(ops[0].table_type, "gpt"s);
        CHECK_EQ(ops[1].flags, "boot,esp"s);
        CHECK_EQ(ops[1].label, "EFI"s);
        CHECK_EQ(ops[2].number, 5U);
        CHECK_EQ(ops[4].flags, "esp"s);
        CHECK_FALSE(ops[4].flag_state);
        CHECK_EQ(ops[5].kind, Kind::SetLabel);

        const auto& mounts = cfg->partition_edits->mounts;
        REQUIRE_EQ(mounts.size(), 2U);
        CHECK(mounts[0].luks);
        CHECK_EQ(mounts[0].luks_mapper_name, "cryptroot"s);
        CHECK_EQ(mounts[0].luks_version, gucc::crypto::LuksVersion::Luks1);
        CHECK_EQ(mounts[0].mount_opts, "noatime"s);
        CHECK_EQ(mounts[1].luks_mapper_name, "crypthome"s);
        CHECK_EQ(mounts[1].luks_version, gucc::crypto::LuksVersion::Luks2);
    }
    SECTION("reports every malformed field at once")
    {
        const auto cfg = parse_installer_config(R"({
            "menus": 1,
            "partition_edits": {
                "ops": [
                    {"op": "shrink", "number": 1},
                    {"op": "resize", "number": 0, "end_bytes": -5, "fs_name": "ntfs", "start_bytes": 4},
                    {"op": "new_table", "table_type": "apm"},
                    "delete"
                ],
                "mounts": [
                    {"mountpoint": "/", "format": "yes"},
                    {"device": "/dev/sda3", "mountpoint": "/home", "luks_mapper": "x"},
                    {"device": "/dev/sda4", "mountpoint": "/srv", "luks_passphrase": "pw"}
                ],
                "extra": 1
            }
        })"sv);
        REQUIRE_FALSE(cfg);
        const auto& error = cfg.error();
        CHECK(error.contains("partition_edits: unknown key 'extra'"sv));
        CHECK(error.contains("partition_edits.ops[0]: 'op' must be one of new_table, create, delete, resize, format, set_flag, set_label, got 'shrink'"sv));
        CHECK(error.contains("partition_edits.ops[1]: unknown key 'start_bytes'"sv));
        CHECK(error.contains("partition_edits.ops[1]: 'size_bytes' is required"sv));
        CHECK(error.contains("partition_edits.ops[1]: 'number' must be a partition number from 1"sv));
        CHECK(error.contains("partition_edits.ops[1]: 'end_bytes' must be a byte count"sv));
        CHECK(error.contains("partition_edits.ops[2]: 'table_type' must be 'gpt' or 'msdos', got 'apm'"sv));
        CHECK(error.contains("partition_edits.ops[3]: must be an object"sv));
        CHECK(error.contains("partition_edits.mounts[0]: 'device' is required"sv));
        CHECK(error.contains("partition_edits.mounts[0]: 'format' must be a boolean"sv));
        CHECK(error.contains("partition_edits.mounts[1]: 'luks_mapper' and 'luks_version' need 'luks_passphrase'"sv));
        CHECK(error.contains("partition_edits.mounts[2]: 'luks_mapper' is required for an encrypted '/srv'"sv));
    }
    SECTION("mounts are required")
    {
        const auto cfg = parse_installer_config(R"({"menus": 1, "partition_edits": {"ops": []}})"sv);
        REQUIRE_FALSE(cfg);
        CHECK(cfg.error().contains("partition_edits: 'mounts' is required"sv));
    }
    SECTION("conflicting layout keys are refused together")
    {
        auto cfg = parse_installer_config(with_edits(R"(,
            "allow_auto_partition": true,
            "luks_passphrase": "pw",
            "partitions": [{"name": "/dev/sda1", "mountpoint": "/", "size": "100%", "type": "root"}])"));
        REQUIRE_MESSAGE(cfg, cfg.error());
        const auto errors = strategy_errors(*cfg);
        CHECK(errors.contains("'partition_edits' and 'partitions' cannot both be set"sv));
        CHECK(errors.contains("'partition_edits' and 'allow_auto_partition' cannot both be set"sv));
        CHECK(errors.contains("with 'partition_edits', set 'luks_passphrase' on the mount to encrypt"sv));
    }
    SECTION("root filesystem must agree with fs_name")
    {
        auto cfg = parse_installer_config(with_edits(""));
        REQUIRE_MESSAGE(cfg, cfg.error());
        cfg->partition_edits->mounts[1].fstype = "xfs";
        CHECK(strategy_errors(*cfg).contains("the '/' mount of 'partition_edits' is 'xfs', but 'fs_name' is 'ext4'"sv));
    }
    SECTION("no zfs root")
    {
        auto cfg = parse_installer_config(with_edits(""));
        REQUIRE_MESSAGE(cfg, cfg.error());
        cfg->fs_name = "zfs";
        cfg->partition_edits->mounts[1].fstype.clear();
        CHECK(strategy_errors(*cfg).contains("'partition_edits' cannot set up a zfs root"sv));
    }
    SECTION("encrypted root needs GRUB or a plain /boot")
    {
        auto cfg = parse_installer_config(with_edits(R"(, "bootloader": "systemd-boot")"));
        REQUIRE_MESSAGE(cfg, cfg.error());
        cfg->partition_edits->mounts[1].luks = true;
        CHECK(strategy_errors(*cfg).contains("bootloader 'systemd-boot' cannot read /boot on the encrypted root"sv));

        cfg->partition_edits->mounts[0].mountpoint = "/boot";
        CHECK(headless_strategy_from_config(*cfg, true));
    }
}

TEST_CASE("package lists config")
{
    install_noop_logger();

    SECTION("parsed")
    {
        const auto cfg = parse_installer_config(R"({"menus": 1, "additional_packages": ["vlc", "obs-studio"], "excluded_packages": ["firefox"]})"sv);
        REQUIRE_MESSAGE(cfg, cfg.error());
        CHECK_EQ(cfg->additional_packages, std::vector{"vlc"s, "obs-studio"s});
        CHECK_EQ(cfg->excluded_packages, std::vector{"firefox"s});
    }
    SECTION("invalid names and overlaps are refused together")
    {
        const auto cfg = parse_installer_config(R"({"menus": 1, "additional_packages": ["vlc", "Bad Name", "-x"], "excluded_packages": ["vlc"]})"sv);
        REQUIRE_FALSE(cfg);
        CHECK(cfg.error().contains("'additional_packages': 'Bad Name' is not a package name"sv));
        CHECK(cfg.error().contains("'additional_packages': '-x' is not a package name"sv));
        CHECK(cfg.error().contains("'vlc' is both in 'additional_packages' and 'excluded_packages'"sv));
    }
    SECTION("must be string arrays")
    {
        CHECK_FALSE(parse_installer_config(R"({"menus": 1, "excluded_packages": "firefox"})"sv));
    }
}

TEST_CASE("headless user defaults")
{
    install_noop_logger();

    SECTION("root_pass is optional and the shell is bash")
    {
        const auto cfg = parse_installer_config(with_edits(""));
        REQUIRE_MESSAGE(cfg, cfg.error());
        CHECK_FALSE(cfg->root_pass);
        CHECK(cachyos::installer::validate_headless_config(*cfg));
        CHECK_EQ(cfg->user_shell, "/bin/bash"s);
    }
    SECTION("server profiles keep bash")
    {
        const auto cfg = parse_installer_config(R"({"menus": 1, "headless_mode": true, "server_profile": "minimal"})"sv);
        REQUIRE_MESSAGE(cfg, cfg.error());
        CHECK_EQ(cfg->user_shell, "/bin/bash"s);
    }
}

TEST_CASE("root password defaults to the user password")
{
    install_noop_logger();
    // detect_system probes modules and the efivarfs mount
    gucc::utils::testing::ScopedCommandStub stub;
    stub.on_prefix("/usr/bin/modprobe "s, {});
    stub.on_prefix("findmnt "s, {.output = "efivarfs"s});

    SECTION("unset")
    {
        const auto cfg = parse_installer_config(with_edits(""));
        REQUIRE_MESSAGE(cfg, cfg.error());
        const auto inputs = cachyos::installer::installer_config_to_inputs(*cfg);
        REQUIRE_MESSAGE(inputs, inputs.error());
        CHECK_EQ(inputs->root_password, "xxxx"s);
        CHECK(std::holds_alternative<strategy::EditLayout>(inputs->ctx.strategy));
    }
    SECTION("explicit")
    {
        const auto cfg = parse_installer_config(with_edits(R"(, "root_pass": "r")"));
        REQUIRE_MESSAGE(cfg, cfg.error());
        const auto inputs = cachyos::installer::installer_config_to_inputs(*cfg);
        REQUIRE_MESSAGE(inputs, inputs.error());
        CHECK_EQ(inputs->root_password, "r"s);
    }
}
