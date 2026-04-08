#include "doctest_compatibility.h"

#include "gucc/system_query.hpp"
#include "gucc/logger.hpp"

#include <string>
#include <vector>

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

using namespace std::string_view_literals;
using namespace std::string_literals;

TEST_CASE("system_query")
{
    SECTION("disk transport conversion test")
    {
        using gucc::disk::DiskTransport;
        using gucc::disk::disk_transport_to_string;
        using gucc::disk::string_to_disk_transport;

        SECTION("transport to string")
        {
            CHECK(disk_transport_to_string(DiskTransport::Sata) == "sata"sv);
            CHECK(disk_transport_to_string(DiskTransport::Nvme) == "nvme"sv);
            CHECK(disk_transport_to_string(DiskTransport::Usb) == "usb"sv);
            CHECK(disk_transport_to_string(DiskTransport::Scsi) == "scsi"sv);
            CHECK(disk_transport_to_string(DiskTransport::Virtio) == "virtio"sv);
            CHECK(disk_transport_to_string(DiskTransport::Unknown) == "unknown"sv);
        }
        SECTION("string to transport")
        {
            CHECK(string_to_disk_transport("sata"sv) == DiskTransport::Sata);
            CHECK(string_to_disk_transport("ata"sv) == DiskTransport::Sata);
            CHECK(string_to_disk_transport("nvme"sv) == DiskTransport::Nvme);
            CHECK(string_to_disk_transport("usb"sv) == DiskTransport::Usb);
            CHECK(string_to_disk_transport("scsi"sv) == DiskTransport::Scsi);
            CHECK(string_to_disk_transport("sas"sv) == DiskTransport::Scsi);
            CHECK(string_to_disk_transport("virtio"sv) == DiskTransport::Virtio);
            CHECK(string_to_disk_transport("unknown"sv) == DiskTransport::Unknown);
            CHECK(string_to_disk_transport(""sv) == DiskTransport::Unknown);
        }
    }

    // NOTE: simply just testing that it compiles as of now
    SECTION("is_device_ssd test")
    {
        using gucc::disk::is_device_ssd;

        SECTION("handles /dev/ prefix")
        {
            [[maybe_unused]] auto result1 = is_device_ssd("/dev/sda"sv);
            [[maybe_unused]] auto result2 = is_device_ssd("sda"sv);
            CHECK(true);
        }
        SECTION("handles nvme partition suffix")
        {
            [[maybe_unused]] auto result1 = is_device_ssd("/dev/nvme0n1"sv);
            [[maybe_unused]] auto result2 = is_device_ssd("/dev/nvme0n1p1"sv);
            [[maybe_unused]] auto result3 = is_device_ssd("nvme0n1p2"sv);
            CHECK(true);
        }
        SECTION("handles regular disk partition suffix")
        {
            [[maybe_unused]] auto result1 = is_device_ssd("/dev/sda"sv);
            [[maybe_unused]] auto result2 = is_device_ssd("/dev/sda1"sv);
            [[maybe_unused]] auto result3 = is_device_ssd("sdb12"sv);
            [[maybe_unused]] auto result4 = is_device_ssd("vda1"sv);
            CHECK(true);
        }
        SECTION("nvme devices fallback to SSD")
        {
            auto result = is_device_ssd("nvme99n99"sv);
            CHECK(result == true);
        }
        SECTION("virtual devices fallback to SSD")
        {
            auto result = is_device_ssd("vd99"sv);
            CHECK(result == true);
        }
    }
    SECTION("format size test")
    {
        using gucc::disk::format_size;

        SECTION("bytes")
        {
            CHECK(format_size(0) == "0B"sv);
            CHECK(format_size(500) == "500B"sv);
            CHECK(format_size(1023) == "1023B"sv);
        }
        SECTION("kibibytes")
        {
            CHECK(format_size(1024) == "1KiB"sv);
            CHECK(format_size(2048) == "2KiB"sv);
            CHECK(format_size(512 * 1024) == "512KiB"sv);
        }
        SECTION("mebibytes")
        {
            CHECK(format_size(1024ULL * 1024) == "1MiB"sv);
            CHECK(format_size(512ULL * 1024 * 1024) == "512MiB"sv);
        }
        SECTION("gibibytes")
        {
            CHECK(format_size(1024ULL * 1024 * 1024) == "1.0GiB"sv);
            CHECK(format_size(500ULL * 1024 * 1024 * 1024) == "500.0GiB"sv);
        }
        SECTION("tebibytes")
        {
            CHECK(format_size(1024ULL * 1024 * 1024 * 1024) == "1.0TiB"sv);
            CHECK(format_size(2ULL * 1024 * 1024 * 1024 * 1024) == "2.0TiB"sv);
        }
    }
    SECTION("parse_partition_number test")
    {
        using gucc::disk::parse_partition_number;

        SECTION("regular disk partitions")
        {
            CHECK(parse_partition_number("sda1"sv) == 1);
            CHECK(parse_partition_number("sda2"sv) == 2);
            CHECK(parse_partition_number("sdb12"sv) == 12);
            CHECK(parse_partition_number("vda1"sv) == 1);
        }
        SECTION("nvme partitions")
        {
            CHECK(parse_partition_number("nvme0n1p1"sv) == 1);
            CHECK(parse_partition_number("nvme0n1p2"sv) == 2);
            CHECK(parse_partition_number("nvme1n1p10"sv) == 10);
        }
        SECTION("full device paths")
        {
            CHECK(parse_partition_number("/dev/sda1"sv) == 1);
            CHECK(parse_partition_number("/dev/nvme0n1p2"sv) == 2);
        }
        SECTION("no partition number")
        {
            CHECK(parse_partition_number("sda"sv) == 0);
            CHECK(parse_partition_number("nvme0n1"sv) == 0);
            CHECK(parse_partition_number("/dev/sda"sv) == 0);
            CHECK(parse_partition_number("/dev/nvme0n1"sv) == 0);
        }
    }
    SECTION("insert_partition_number test")
    {
        using gucc::disk::insert_partition_number;

        SECTION("regular disk partitions")
        {
            REQUIRE_EQ(insert_partition_number("sda3"sv, 1), "sda1"sv);
            REQUIRE_EQ(insert_partition_number("sda1"sv, 2), "sda2"sv);
            REQUIRE_EQ(insert_partition_number("sdb"sv, 12), "sdb12"sv);
            REQUIRE_EQ(insert_partition_number("vda"sv, 1), "vda1"sv);
        }
        SECTION("nvme partitions")
        {
            REQUIRE_EQ(insert_partition_number("nvme0n1"sv, 1),  "nvme0n1p1"sv);
            REQUIRE_EQ(insert_partition_number("nvme0n1"sv, 2), "nvme0n1p2"sv);
            REQUIRE_EQ(insert_partition_number("nvme1n1"sv, 10), "nvme1n1p10"sv);
        }
        SECTION("full device paths")
        {
            REQUIRE_EQ(insert_partition_number("/dev/sda1"sv, 1), "/dev/sda1"sv);
            REQUIRE_EQ(insert_partition_number("/dev/nvme0n1p2"sv, 2), "/dev/nvme0n1p2"sv);
        }
        SECTION("mix with nvme")
        {
            REQUIRE_EQ(insert_partition_number("sdc12"sv, 2), "sdc2"sv);
            REQUIRE_EQ(insert_partition_number("nvme0n1"sv, 2), "nvme0n1p2"sv);
            REQUIRE_EQ(insert_partition_number("/dev/sda"sv, 10), "/dev/sda10");
            REQUIRE_EQ(insert_partition_number("/dev/nvme0n1"sv, 10), "/dev/nvme0n1p10"sv);
        }
        SECTION("mmc partitions")
        {
            REQUIRE_EQ(insert_partition_number("/dev/mmcblk0"sv, 1), "/dev/mmcblk0p1"sv);
            REQUIRE_EQ(insert_partition_number("mmcblk1p2"sv, 3), "mmcblk1p3"sv);
        }
    }
    SECTION("get_disk_name_from_device test")
    {
        using gucc::disk::get_disk_name_from_device;

        SECTION("regular disks with /dev/ prefix")
        {
            CHECK(get_disk_name_from_device("/dev/sda"sv) == "sda"sv);
            CHECK(get_disk_name_from_device("/dev/sda1"sv) == "sda"sv);
            CHECK(get_disk_name_from_device("/dev/sdb12"sv) == "sdb"sv);
            CHECK(get_disk_name_from_device("/dev/vda1"sv) == "vda"sv);
        }
        SECTION("regular disks without /dev/ prefix")
        {
            CHECK(get_disk_name_from_device("sda"sv) == "sda"sv);
            CHECK(get_disk_name_from_device("sda1"sv) == "sda"sv);
            CHECK(get_disk_name_from_device("sdb12"sv) == "sdb"sv);
        }
        SECTION("nvme disks with /dev/ prefix")
        {
            CHECK(get_disk_name_from_device("/dev/nvme0n1"sv) == "nvme0n1"sv);
            CHECK(get_disk_name_from_device("/dev/nvme0n1p1"sv) == "nvme0n1"sv);
            CHECK(get_disk_name_from_device("/dev/nvme0n1p2"sv) == "nvme0n1"sv);
            CHECK(get_disk_name_from_device("/dev/nvme1n1p10"sv) == "nvme1n1"sv);
        }
        SECTION("nvme disks without /dev/ prefix")
        {
            CHECK(get_disk_name_from_device("nvme0n1"sv) == "nvme0n1"sv);
            CHECK(get_disk_name_from_device("nvme0n1p1"sv) == "nvme0n1"sv);
            CHECK(get_disk_name_from_device("nvme0n1p2"sv) == "nvme0n1"sv);
        }
        SECTION("mmc disks")
        {
            CHECK(get_disk_name_from_device("/dev/mmcblk0"sv) == "mmcblk0"sv);
            CHECK(get_disk_name_from_device("/dev/mmcblk0p2"sv) == "mmcblk0"sv);
        }
        SECTION("virtio disks")
        {
            CHECK(get_disk_name_from_device("/dev/vda"sv) == "vda"sv);
            CHECK(get_disk_name_from_device("/dev/vda1"sv) == "vda"sv);
            CHECK(get_disk_name_from_device("vdb2"sv) == "vdb"sv);
        }
    }
    SECTION("parse_lsblk_disks_json test")
    {
        using gucc::disk::parse_lsblk_disks_json;
        using gucc::disk::DiskTransport;

        SECTION("empty json output")
        {
            auto disks = parse_lsblk_disks_json(""sv);
            CHECK(disks.empty());
        }
        SECTION("empty blockdevices array")
        {
            constexpr auto json = R"({"blockdevices":[]})"sv;
            auto disks          = parse_lsblk_disks_json(json);
            CHECK(disks.empty());
        }
        SECTION("single disk without partitions")
        {
            constexpr auto json = R"({
                "blockdevices": [
                    {
                        "name": "/dev/sda",
                        "type": "disk",
                        "size": 500107862016,
                        "model": "Samsung SSD 860",
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": "gpt",
                        "rm": false,
                        "ro": false,
                        "tran": "sata"
                    }
                ]
            })"sv;

            auto disks = parse_lsblk_disks_json(json);
            REQUIRE(disks.size() == 1);

            const auto& disk = disks[0];
            CHECK(disk.device == "/dev/sda"sv);
            CHECK(disk.model.has_value());
            CHECK(disk.model.value() == "Samsung SSD 860"sv);
            CHECK(disk.size == 500107862016ULL);
            CHECK(disk.pttype.has_value());
            CHECK(disk.pttype.value() == "gpt"sv);
            CHECK(disk.is_removable == false);
            CHECK(disk.transport == DiskTransport::Sata);
            CHECK(disk.partitions.empty());
        }
        SECTION("disk with partitions")
        {
            constexpr auto json = R"({
                "blockdevices": [
                    {
                        "name": "/dev/nvme0n1",
                        "type": "disk",
                        "size": 1000204886016,
                        "model": "Samsung SSD 980 PRO",
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": "gpt",
                        "rm": false,
                        "ro": false,
                        "tran": "nvme",
                        "children": [
                            {
                                "name": "/dev/nvme0n1p1",
                                "type": "part",
                                "size": 536870912,
                                "model": null,
                                "fstype": "vfat",
                                "label": "EFI",
                                "uuid": "ABCD-1234",
                                "partuuid": "12345678-1234-1234-1234-123456789abc",
                                "mountpoints": ["/boot/efi"],
                                "pttype": null,
                                "rm": false,
                                "ro": false,
                                "tran": null
                            },
                            {
                                "name": "/dev/nvme0n1p2",
                                "type": "part",
                                "size": 999667998720,
                                "model": null,
                                "fstype": "btrfs",
                                "label": "CachyOS",
                                "uuid": "87654321-4321-4321-4321-210987654321",
                                "partuuid": "87654321-1234-1234-1234-123456789def",
                                "mountpoints": ["/"],
                                "pttype": null,
                                "rm": false,
                                "ro": false,
                                "tran": null
                            }
                        ]
                    }
                ]
            })"sv;

            auto disks = parse_lsblk_disks_json(json);
            REQUIRE(disks.size() == 1);

            const auto& disk = disks[0];
            CHECK(disk.device == "/dev/nvme0n1"sv);
            CHECK(disk.model.value() == "Samsung SSD 980 PRO"sv);
            CHECK(disk.size == 1000204886016ULL);
            CHECK(disk.transport == DiskTransport::Nvme);
            CHECK(disk.pttype.value() == "gpt"sv);
            REQUIRE(disk.partitions.size() == 2);

            const auto& p1 = disk.partitions[0];
            CHECK(p1.device == "/dev/nvme0n1p1"sv);
            CHECK(p1.fstype == "vfat"sv);
            CHECK(p1.label.value() == "EFI"sv);
            CHECK(p1.uuid.value() == "ABCD-1234"sv);
            CHECK(p1.partuuid.value() == "12345678-1234-1234-1234-123456789abc"sv);
            CHECK(p1.size == 536870912ULL);
            CHECK(p1.mountpoints.size() == 1);
            CHECK(p1.mountpoints[0] == "/boot/efi"sv);
            CHECK(p1.is_mounted == true);
            CHECK(p1.part_number == 1);

            const auto& p2 = disk.partitions[1];
            CHECK(p2.device == "/dev/nvme0n1p2"sv);
            CHECK(p2.fstype == "btrfs"sv);
            CHECK(p2.label.value() == "CachyOS"sv);
            CHECK(p2.uuid.value() == "87654321-4321-4321-4321-210987654321"sv);
            CHECK(p2.mountpoints.size() == 1);
            CHECK(p2.mountpoints[0] == "/"sv);
            CHECK(p2.is_mounted == true);
            CHECK(p2.part_number == 2);
        }
        SECTION("multiple disks")
        {
            constexpr auto json = R"({
                "blockdevices": [
                    {
                        "name": "/dev/sda",
                        "type": "disk",
                        "size": 500107862016,
                        "model": "Samsung SSD 860",
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": "gpt",
                        "rm": false,
                        "ro": false,
                        "tran": "sata"
                    },
                    {
                        "name": "/dev/sdb",
                        "type": "disk",
                        "size": 2000398934016,
                        "model": "WD Blue HDD",
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": "gpt",
                        "rm": false,
                        "ro": false,
                        "tran": "sata"
                    }
                ]
            })"sv;

            auto disks = parse_lsblk_disks_json(json);
            REQUIRE(disks.size() == 2);
            CHECK(disks[0].device == "/dev/sda"sv);
            CHECK(disks[0].model.value() == "Samsung SSD 860"sv);
            CHECK(disks[1].device == "/dev/sdb"sv);
            CHECK(disks[1].model.value() == "WD Blue HDD"sv);
        }
        SECTION("removable USB disk")
        {
            constexpr auto json = R"({
                "blockdevices": [
                    {
                        "name": "/dev/sdc",
                        "type": "disk",
                        "size": 32010928128,
                        "model": "USB Flash Drive",
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": "dos",
                        "rm": true,
                        "ro": false,
                        "tran": "usb"
                    }
                ]
            })"sv;

            auto disks = parse_lsblk_disks_json(json);
            REQUIRE(disks.size() == 1);

            const auto& disk = disks[0];
            CHECK(disk.device == "/dev/sdc"sv);
            CHECK(disk.is_removable == true);
            CHECK(disk.transport == DiskTransport::Usb);
            CHECK(disk.pttype.value() == "dos"sv);
        }
        SECTION("virtio disk")
        {
            constexpr auto json = R"({
                "blockdevices": [
                    {
                        "name": "/dev/vda",
                        "type": "disk",
                        "size": 53687091200,
                        "model": null,
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": "gpt",
                        "rm": false,
                        "ro": false,
                        "tran": "virtio"
                    }
                ]
            })"sv;

            auto disks = parse_lsblk_disks_json(json);
            REQUIRE(disks.size() == 1);

            const auto& disk = disks[0];
            CHECK(disk.device == "/dev/vda"sv);
            CHECK(!disk.model.has_value());
            CHECK(disk.transport == DiskTransport::Virtio);
        }
        SECTION("mixed device types - only disks returned")
        {
            constexpr auto json = R"({
                "blockdevices": [
                    {
                        "name": "/dev/sda",
                        "type": "disk",
                        "size": 500107862016,
                        "model": "Samsung SSD 860",
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": "gpt",
                        "rm": false,
                        "ro": false,
                        "tran": "sata"
                    },
                    {
                        "name": "/dev/sr0",
                        "type": "rom",
                        "size": 0,
                        "model": "DVD-RW Drive",
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": null,
                        "rm": true,
                        "ro": false,
                        "tran": "sata"
                    },
                    {
                        "name": "/dev/zram0",
                        "type": "disk",
                        "size": 8589934592,
                        "model": null,
                        "fstype": "swap",
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": ["[SWAP]"],
                        "pttype": null,
                        "rm": false,
                        "ro": false,
                        "tran": null
                    },
                    {
                        "name": "/dev/loop0",
                        "type": "loop",
                        "size": 12345678,
                        "model": null,
                        "fstype": "squashfs",
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": ["/snap/core/1234"],
                        "pttype": null,
                        "rm": false,
                        "ro": true,
                        "tran": null
                    }
                ]
            })"sv;

            auto disks = parse_lsblk_disks_json(json);
            REQUIRE(disks.size() == 1);
            CHECK(disks[0].device == "/dev/sda"sv);
            CHECK(disks[0].model.value() == "Samsung SSD 860"sv);
        }
        SECTION("partition without mountpoint")
        {
            constexpr auto json = R"({
                "blockdevices": [
                    {
                        "name": "/dev/sda",
                        "type": "disk",
                        "size": 500107862016,
                        "model": "Test Disk",
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": "gpt",
                        "rm": false,
                        "ro": false,
                        "tran": "sata",
                        "children": [
                            {
                                "name": "/dev/sda1",
                                "type": "part",
                                "size": 250053869568,
                                "model": null,
                                "fstype": "ext4",
                                "label": "DataPartition",
                                "uuid": "11111111-1111-1111-1111-111111111111",
                                "partuuid": "22222222-2222-2222-2222-222222222222",
                                "mountpoints": [],
                                "pttype": null,
                                "rm": false,
                                "ro": false,
                                "tran": null
                            }
                        ]
                    }
                ]
            })"sv;

            auto disks = parse_lsblk_disks_json(json);
            REQUIRE(disks.size() == 1);
            REQUIRE(disks[0].partitions.size() == 1);

            const auto& part = disks[0].partitions[0];
            CHECK(part.device == "/dev/sda1"sv);
            CHECK(part.mountpoints.empty());
            CHECK(part.is_mounted == false);
            CHECK(part.part_number == 1);
        }
        SECTION("transport detection fallback from device name")
        {
            constexpr auto json = R"({
                "blockdevices": [
                    {
                        "name": "/dev/nvme1n1",
                        "type": "disk",
                        "size": 512110190592,
                        "model": "NVMe Drive",
                        "fstype": null,
                        "label": null,
                        "uuid": null,
                        "partuuid": null,
                        "mountpoints": [],
                        "pttype": "gpt",
                        "rm": false,
                        "ro": false,
                        "tran": null
                    }
                ]
            })"sv;

            auto disks = parse_lsblk_disks_json(json);
            REQUIRE(disks.size() == 1);
            CHECK(disks[0].transport == DiskTransport::Nvme);
        }
    }
}

TEST_CASE("parse_lsblk_disks_json is_ssd probing")
{
    using gucc::disk::parse_lsblk_disks_json;

    auto noop_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    spdlog::set_default_logger(std::make_shared<spdlog::logger>("default", noop_sink));

    static constexpr auto kJson = R"({"blockdevices":[
  {"name":"/dev/sda", "type":"disk", "size":500107862016, "model":"HDD", "rm":false, "tran":"sata", "pttype":"gpt",
   "children":[{"name":"/dev/sda1", "type":"part", "size":536870912, "fstype":"vfat", "mountpoints":[null]}]},
  {"name":"/dev/nvme0n1", "type":"disk", "size":1000204886016, "model":"NVMe", "rm":false, "tran":"nvme", "pttype":"gpt"}
]})"sv;

    constexpr auto noop_ssd = [](std::string_view) { return false; };

    SECTION("per disk")
    {
        std::vector<std::string> asked{};
        const auto disks = parse_lsblk_disks_json(kJson, [&asked](std::string_view device) {
            asked.emplace_back(device);
            return device == "/dev/sda"sv;
        });
        REQUIRE_EQ(disks.size(), 2u);
        CHECK(disks[0].is_ssd);
        CHECK_FALSE(disks[1].is_ssd);
        CHECK_EQ(asked, std::vector<std::string>{"/dev/sda", "/dev/nvme0n1"});
    }
    SECTION("stderr noise")
    {
        const auto input = "lsblk: /dev/loop0: failed to open\n"s + std::string{kJson};
        const auto disks = parse_lsblk_disks_json(input, noop_ssd);
        REQUIRE_EQ(disks.size(), 2u);
        CHECK_EQ(disks[0].partitions.size(), 1u);
    }
    SECTION("negative size is rejected")
    {
        const auto disks = parse_lsblk_disks_json(R"({"blockdevices":[{"name":"/dev/sdz","type":"disk","size":-1}]})"sv, noop_ssd);
        REQUIRE_EQ(disks.size(), 1u);
        CHECK_EQ(disks[0].size, 0u);
    }
    SECTION("non-object elements do not abort")
    {
        const auto disks = parse_lsblk_disks_json(R"({"blockdevices":[1, null, {"name":"/dev/sdy","type":"disk","children":["x", 3, {"name":"/dev/sdy1","type":"part"}]}]})"sv,
            noop_ssd);
        REQUIRE_EQ(disks.size(), 1u);
        REQUIRE_EQ(disks[0].partitions.size(), 1u);
        CHECK_EQ(disks[0].partitions[0].device, "/dev/sdy1"sv);
        CHECK_EQ(disks[0].partitions[0].part_number, 1u);
    }
    SECTION("malformed input")
    {
        CHECK(parse_lsblk_disks_json("not json"sv, noop_ssd).empty());
        CHECK(parse_lsblk_disks_json(R"({"blockdevices":[)"sv, noop_ssd).empty());
        CHECK(parse_lsblk_disks_json(R"([])"sv, noop_ssd).empty());
        CHECK(parse_lsblk_disks_json(R"({"blockdevices":"sda"})"sv, noop_ssd).empty());
    }
}

TEST_CASE("parse_zvol_list")
{
    using gucc::disk::detail::parse_zvol_list;

    SECTION("name and volsize columns")
    {
        const auto zvols = parse_zvol_list("tank/swap\t8G\ntank/vm/disk0\t32G\n"sv);
        REQUIRE_EQ(zvols.size(), 2u);
        CHECK_EQ(zvols[0].name, "tank/swap"sv);
        CHECK_EQ(zvols[0].volsize, "8G"sv);
        CHECK_EQ(zvols[1].name, "tank/vm/disk0"sv);
        CHECK_EQ(zvols[1].volsize, "32G"sv);
    }
    SECTION("row without size")
    {
        const auto zvols = parse_zvol_list("tank/odd"sv);
        REQUIRE_EQ(zvols.size(), 1u);
        CHECK_EQ(zvols[0].name, "tank/odd"sv);
        CHECK(zvols[0].volsize.empty());
    }
    SECTION("empty output and blank lines")
    {
        CHECK(parse_zvol_list(""sv).empty());
        CHECK_EQ(parse_zvol_list("\n\ntank/a\t1G\n\n"sv).size(), 1u);
    }
}
