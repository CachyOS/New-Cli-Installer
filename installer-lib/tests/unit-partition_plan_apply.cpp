#include "doctest_compatibility.h"

#include "cachyos/partition_planner.hpp"

// import gucc
#include "gucc/logger.hpp"
#include "gucc/testing/command_stub.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

using gucc::utils::testing::ScopedCommandStub;

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace planner = cachyos::installer::partition_planner;

namespace {

void install_noop_logger() {
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);
}

using Lines = std::vector<std::string>;
using Kind  = planner::PartitionOp::Kind;

constexpr std::uint64_t kMiB{1024ULL * 1024ULL};
constexpr std::uint64_t kGiB{1024ULL * kMiB};

// sda1 ntfs at 1 MiB, the new sda2 at 10 GiB
constexpr auto kLsblkJson = R"({"blockdevices": [
  {"name": "/dev/sda1", "type": "part", "fstype": "ntfs", "uuid": null, "pkname": "/dev/sda", "start": 2048, "size": 10736369664, "parttypename": "Microsoft basic data"},
  {"name": "/dev/sda2", "type": "part", "fstype": null, "uuid": null, "pkname": "/dev/sda", "start": 20971520, "size": 1073741824, "parttypename": "EFI System"}
]})"sv;

// sda1 ntfs over the first 30 GiB of the 40 GiB disk, before the plan
constexpr auto kLsblkBeforeJson = R"({"blockdevices": [
  {"name": "/dev/sda1", "type": "part", "fstype": "ntfs", "uuid": null, "pkname": "/dev/sda", "start": 2048, "size": 32212254720, "parttypename": "Microsoft basic data"}
]})"sv;

constexpr auto kDiskJson = R"({"blockdevices": [{"name": "/dev/sda", "type": "disk", "size": 42949672960, "pttype": "gpt"}]})"sv;

auto has_mutation(const ScopedCommandStub& stub) -> bool {
    return std::ranges::contains(stub.calls(), gucc::utils::ProcessKind::Mutate, &gucc::utils::testing::RecordedCall::kind);
}

auto mentions(const std::vector<std::string>& errors, std::string_view needle) -> bool {
    return std::ranges::any_of(errors, [needle](std::string_view error) { return error.contains(needle); });
}

// 40 GiB gpt disk: sda1 the ESP, sda2 ntfs up to 30 GiB, free space behind it
auto alongside_disk() -> planner::DiskSnapshot {
    return planner::DiskSnapshot{
        .device     = "/dev/sda",
        .size_bytes = 40 * kGiB,
        .table_type = "gpt",
        .partitions = {
            {.number = 1, .start_bytes = kMiB, .end_bytes = (513 * kMiB) - 1, .size_bytes = 512 * kMiB, .device = "/dev/sda1", .fstype = "vfat"},
            {.number = 2, .start_bytes = 513 * kMiB, .end_bytes = (30 * kGiB) - 1, .size_bytes = (30 * kGiB) - (513 * kMiB), .device = "/dev/sda2", .fstype = "ntfs"},
        },
        .shrink_limits = {{.number = 2, .min_bytes = 8 * kGiB}},
    };
}

auto alongside_mounts() -> std::vector<planner::StagedMount> {
    return {
        {.created = true, .mountpoint = "/", .fstype = "ext4", .format_requested = true},
        {.device = "/dev/sda1", .mountpoint = "/boot/efi", .fstype = "vfat", .is_esp = true},
    };
}

}  // namespace

TEST_CASE("apply_partition_plan")
{
    install_noop_logger();
    ScopedCommandStub stub;
    // lsblk shows the new partition only once parted made it
    bool table_written{};
    stub.on([&table_written](const gucc::utils::InterceptedCommand& cmd) {
        table_written = table_written || cmd.command_line.contains(" mkpart "sv);
        return cmd.command_line.contains(" mkpart "sv);
    },
        {});
    stub.on_prefix("lsblk -d "s, {.output = std::string{kDiskJson}});
    stub.on([&table_written](const gucc::utils::InterceptedCommand& cmd) { return !table_written && cmd.command_line.starts_with("lsblk -f "sv); },
        {.output = std::string{kLsblkBeforeJson}});
    stub.on_prefix("lsblk -f "s, {.output = std::string{kLsblkJson}});
    stub.on_prefix("/usr/bin/ntfsresize --info "s, {.output = "You might resize at 5000000000 bytes or 5000 MB (freeing 25000 MB).\n"s});
    stub.on_prefix("udevadm "s, {});
    stub.on_prefix("/usr/bin/"s, {});

    SECTION("shrink, create and mount the new partition as root")
    {
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Resize, .number = 1, .end_bytes = 10737418239, .size_bytes = 10736369664, .fstype = "ntfs"},
            {.kind = Kind::Create, .start_bytes = 10737418240, .end_bytes = 11811160063, .fstype = "ext4", .flags = "boot"},
        };
        const std::vector<planner::StagedMount> mounts{
            {.created = true, .mountpoint = "/", .fstype = "ext4", .format_requested = true},
        };
        const auto res = planner::apply_partition_plan("/dev/sda"sv, ops, mounts, false);
        REQUIRE_MESSAGE(res, res.error());
        REQUIRE_EQ(res->root.device, "/dev/sda2"s);
        REQUIRE_EQ(res->root.fstype, "ext4"s);

        const auto lines = stub.command_lines();
        REQUIRE(std::ranges::contains(lines, "/usr/bin/ntfsresize --force --no-progress-bar --size 10736369664 /dev/sda1"s));
        REQUIRE(std::ranges::contains(lines, "/usr/bin/parted ---pretend-input-tty /dev/sda unit B resizepart 1 10737418239B"s));
        REQUIRE(std::ranges::contains(lines, "/usr/bin/mkfs.ext4 -q /dev/sda2"s));
        REQUIRE(std::ranges::contains(lines, "/usr/bin/parted -s -a optimal /dev/sda set 2 boot on"s));
    }
    SECTION("shrinking below the probed minimum is refused before any change")
    {
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Resize, .number = 1, .end_bytes = (4 * kGiB) - 1, .size_bytes = 4 * kGiB - kMiB, .fstype = "ntfs"},
        };
        const std::vector<planner::StagedMount> mounts{{.device = "/dev/sda1", .mountpoint = "/", .fstype = "ntfs"}};
        const auto res = planner::apply_partition_plan("/dev/sda"sv, ops, mounts, false);
        REQUIRE_FALSE(res);
        CHECK(res.error().contains("below the 6073741824 byte minimum"sv));
        CHECK_FALSE(has_mutation(stub));
    }
    SECTION("refuses a plan without root")
    {
        const std::vector<planner::StagedMount> mounts{
            {.device = "/dev/sda1", .mountpoint = "/home", .fstype = "ext4"},
        };
        REQUIRE_FALSE(planner::apply_partition_plan("/dev/sda"sv, {}, mounts, false));
        CHECK_FALSE(has_mutation(stub));
    }
    SECTION("created row without a Create op")
    {
        const std::vector<planner::StagedMount> mounts{{.created = true, .mountpoint = "/", .fstype = "ext4"}};
        REQUIRE_FALSE(planner::apply_partition_plan("/dev/sda"sv, {}, mounts, false));
        CHECK_FALSE(has_mutation(stub));
    }
}

TEST_CASE("validate_partition_plan")
{
    SECTION("an alongside plan passes")
    {
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Resize, .number = 2, .end_bytes = (20 * kGiB) - 1, .size_bytes = (20 * kGiB) - (513 * kMiB), .fstype = "ntfs"},
            {.kind = Kind::Create, .start_bytes = 20 * kGiB, .end_bytes = (40 * kGiB) - kMiB - 1, .fstype = "ext4"},
        };
        const auto res = planner::validate_partition_plan(alongside_disk(), ops, alongside_mounts(), true);
        REQUIRE_MESSAGE(res, fmt::format("{}", fmt::join(res.error(), "; ")));
    }
    SECTION("collects every problem in one pass")
    {
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Create, .start_bytes = kGiB, .end_bytes = 2 * kGiB, .fstype = "ext4"},
            {.kind = Kind::Delete, .number = 7},
            {.kind = Kind::Resize, .number = 1, .end_bytes = (256 * kMiB) - 1, .size_bytes = 100 * kMiB, .fstype = "vfat"},
            {.kind = Kind::Resize, .number = 2, .end_bytes = (5 * kGiB) - 1, .size_bytes = 4 * kGiB, .fstype = "ntfs"},
            {.kind = Kind::Format, .number = 2, .fstype = "reiserfs"},
        };
        const std::vector<planner::StagedMount> mounts{
            {.device = "/dev/sda2", .mountpoint = "/home", .fstype = "ntfs"},
            {.device = "/dev/sda1", .mountpoint = "/home", .fstype = "vfat"},
        };
        const auto res = planner::validate_partition_plan(alongside_disk(), ops, mounts, true);
        REQUIRE_FALSE(res);
        const auto& errors = res.error();
        CHECK(mentions(errors, "op 1 (create): [1073741824, 2147483648] is not inside free space"sv));
        CHECK(mentions(errors, "op 2 (delete): partition 7 does not exist"sv));
        CHECK(mentions(errors, "op 3 (resize): only ext4 and ntfs can be shrunk, got 'vfat'"sv));
        CHECK(mentions(errors, "op 4 (resize): filesystem size 4294967296 is below the 8589934592 byte minimum"sv));
        CHECK(mentions(errors, "op 5 (format): cannot format as 'reiserfs'"sv));
        CHECK(mentions(errors, "mountpoint '/home' is used more than once"sv));
        CHECK(mentions(errors, "no partition is mounted at '/'"sv));
        CHECK(mentions(errors, "a UEFI install needs a mount marked as the EFI system partition"sv));
    }
    SECTION("overlapping creates")
    {
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Create, .start_bytes = 30 * kGiB, .end_bytes = (35 * kGiB) - 1, .fstype = "ext4"},
            {.kind = Kind::Create, .start_bytes = 34 * kGiB, .end_bytes = (36 * kGiB) - 1},
        };
        const auto res = planner::validate_partition_plan(alongside_disk(), ops, alongside_mounts(), true);
        REQUIRE_FALSE(res);
        REQUIRE_EQ(res.error(), std::vector{"op 2 (create): [36507222016, 38654705663] is not inside free space"s});
    }
    SECTION("growing is not a shrink")
    {
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Resize, .number = 2, .end_bytes = (35 * kGiB) - 1, .size_bytes = 20 * kGiB, .fstype = "ntfs"},
            {.kind = Kind::Create, .start_bytes = 36 * kGiB, .end_bytes = (37 * kGiB) - 1},
        };
        const auto res = planner::validate_partition_plan(alongside_disk(), ops, alongside_mounts(), true);
        REQUIRE_FALSE(res);
        CHECK(mentions(res.error(), "resize only shrinks"sv));
    }
    SECTION("mounted partitions are left alone")
    {
        auto disk                      = alongside_disk();
        disk.partitions[1].mountpoints = {"/run/media/win"};
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Delete, .number = 2},
            {.kind = Kind::Create, .start_bytes = 1 * kGiB, .end_bytes = (40 * kGiB) - kMiB - 1, .fstype = "ext4"},
        };
        const auto res = planner::validate_partition_plan(disk, ops, alongside_mounts(), true);
        REQUIRE_FALSE(res);
        REQUIRE_EQ(res.error(), std::vector{"op 1 (delete): /dev/sda2 is mounted at /run/media/win"s});
    }
    SECTION("new partitions take the lowest free number")
    {
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Delete, .number = 2},
            {.kind = Kind::Create, .start_bytes = 1 * kGiB, .end_bytes = (40 * kGiB) - kMiB - 1, .fstype = "ext4"},
        };
        auto mounts = alongside_mounts();
        // the replacement is sda2 again
        mounts[0] = {.device = "/dev/sda2", .mountpoint = "/", .fstype = "ext4", .format_requested = true};
        REQUIRE(planner::validate_partition_plan(alongside_disk(), ops, mounts, true));

        mounts[0].device = "/dev/sda3";
        const auto res   = planner::validate_partition_plan(alongside_disk(), ops, mounts, true);
        REQUIRE_FALSE(res);
        REQUIRE_EQ(res.error(), std::vector{"mount '/': /dev/sda3 does not exist once the ops ran"s});
    }
    SECTION("a new table on a blank disk")
    {
        auto disk = alongside_disk();
        disk.partitions.clear();
        disk.table_type.clear();
        std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Create, .start_bytes = kMiB, .end_bytes = (513 * kMiB) - 1, .fstype = "vfat", .flags = "esp"},
            {.kind = Kind::Create, .start_bytes = 513 * kMiB, .end_bytes = (40 * kGiB) - kMiB - 1},
        };
        const std::vector<planner::StagedMount> mounts{
            {.device = "/dev/sda1", .mountpoint = "/boot", .fstype = "vfat", .is_esp = true},
            {.created = true, .mountpoint = "/", .fstype = "btrfs", .format_requested = true, .luks = true, .luks_passphrase = "pw", .luks_mapper_name = "cryptroot"},
        };
        const auto without_table = planner::validate_partition_plan(disk, ops, mounts, true);
        REQUIRE_FALSE(without_table);
        CHECK(mentions(without_table.error(), "/dev/sda has no partition table, add a new_table op first"sv));

        ops.insert(ops.begin(), {.kind = Kind::NewTable, .table_type = "gpt"});
        const auto res = planner::validate_partition_plan(disk, ops, mounts, true);
        REQUIRE_MESSAGE(res, fmt::format("{}", fmt::join(res.error(), "; ")));
    }
    SECTION("incomplete LUKS rows")
    {
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Create, .start_bytes = 30 * kGiB, .end_bytes = (40 * kGiB) - kMiB - 1, .fstype = "ext4"},
        };
        auto mounts      = alongside_mounts();
        mounts[0].luks   = true;
        mounts[0].format_requested = false;
        const auto res   = planner::validate_partition_plan(alongside_disk(), ops, mounts, true);
        REQUIRE_FALSE(res);
        CHECK_EQ(res.error(), std::vector{
                                  "mount '/': LUKS passphrase is empty"s,
                                  "mount '/': LUKS mapper name is empty"s,
                                  "mount '/': LUKS wipes the partition, so the mount must request a format"s,
                                  "mount '/': the create op of a LUKS partition must leave the filesystem empty"s,
                              });
    }
    SECTION("msdos holds four primary partitions")
    {
        auto disk       = alongside_disk();
        disk.table_type = "dos";
        const std::vector<planner::PartitionOp> ops{
            {.kind = Kind::Create, .start_bytes = 30 * kGiB, .end_bytes = (31 * kGiB) - 1},
            {.kind = Kind::Create, .start_bytes = 31 * kGiB, .end_bytes = (32 * kGiB) - 1},
            {.kind = Kind::Create, .start_bytes = 32 * kGiB, .end_bytes = (33 * kGiB) - 1, .fstype = "ext4"},
        };
        const auto res = planner::validate_partition_plan(disk, ops, alongside_mounts(), false);
        REQUIRE_FALSE(res);
        REQUIRE_EQ(res.error(), std::vector{"op 3 (create): an msdos table holds 4 primary partitions"s});
    }
}

TEST_CASE("list_partitions and list_free_space")
{
    install_noop_logger();
    ScopedCommandStub stub;
    stub.on_prefix("lsblk -f "s, {.output = std::string{kLsblkJson}});
    // 20 GiB disk
    stub.on_prefix("lsblk -d "s, {.output = R"({"blockdevices": [{"name": "/dev/sda", "type": "disk", "size": 21474836480}]})"s});

    const auto parts = planner::list_partitions("/dev/sda"sv);
    REQUIRE_EQ(parts.size(), 2U);
    REQUIRE_EQ(parts[1].number, 2U);
    REQUIRE_EQ(parts[1].start_bytes, 10737418240U);
    REQUIRE_EQ(parts[1].flags, "boot, esp"s);
    REQUIRE(parts[0].flags.empty());

    // the gap behind sda2, minus the GPT backup reserve
    const auto gaps = planner::list_free_space("/dev/sda"sv);
    REQUIRE_EQ(gaps.size(), 1U);
    REQUIRE_EQ(gaps[0].start_bytes, 11811160064U);
    REQUIRE_EQ(gaps[0].end_bytes, 21474836480U - (1024U * 1024U) - 1U);
}

TEST_CASE("free_regions")
{
    constexpr std::uint64_t kTotal{10 * kGiB};
    const auto part = [](std::uint32_t number, std::uint64_t start, std::uint64_t size) {
        return planner::PartitionEntry{.number = number, .start_bytes = start, .end_bytes = start + size - 1, .size_bytes = size};
    };

    SECTION("empty disk keeps both edges clear")
    {
        const auto gaps = planner::free_regions(kTotal, {});
        REQUIRE_EQ(gaps.size(), 1U);
        CHECK_EQ(gaps[0].start_bytes, kMiB);
        CHECK_EQ(gaps[0].size_bytes, kTotal - 2 * kMiB);
    }
    SECTION("gaps under 1 MiB and empty partitions are ignored")
    {
        const auto gaps = planner::free_regions(kTotal, {part(1, kMiB, kGiB), part(2, kMiB + kGiB + 4096, kGiB), part(3, 5 * kGiB, 0)});
        REQUIRE_EQ(gaps.size(), 1U);
        CHECK_EQ(gaps[0].start_bytes, kMiB + 2 * kGiB + 4096);
        CHECK_EQ(gaps[0].end_bytes, kTotal - kMiB - 1);
    }
    SECTION("disk too small")
    {
        CHECK(planner::free_regions(2 * kMiB, {}).empty());
    }
}
