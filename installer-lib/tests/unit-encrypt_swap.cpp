#include "doctest_compatibility.h"

#include "cachyos/steps.hpp"

#include "gucc/file_utils.hpp"
#include "gucc/logger.hpp"
#include "gucc/testing/command_stub.hpp"

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>

#include <unistd.h>

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

namespace fs = std::filesystem;
using gucc::utils::testing::ScopedCommandStub;

using namespace std::string_literals;
using namespace std::string_view_literals;

TEST_CASE("encrypt swap")
{
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);

    static constexpr auto FSTAB = "UUID=root / ext4 defaults 0 1\nUUID=swap none swap defaults 0 0\n"sv;

    const auto root = fs::temp_directory_path() / ("cachyos-encrypt-swap-" + std::to_string(::getpid()));
    fs::create_directories(root / "etc");
    REQUIRE(gucc::file_utils::write_file((root / "etc/fstab").string(), FSTAB));
    const auto crypttab = (root / "etc/crypttab").string();
    const auto fstab    = [&root] { return gucc::file_utils::read_whole_file((root / "etc/fstab").string()); };

    cachyos::installer::InstallContext ctx{};
    ctx.mountpoint   = root.string();
    ctx.encrypt_swap = true;

    ScopedCommandStub stub;

    SECTION("partition: PARTUUID instead of the kernel name")
    {
        ctx.swap_device = "/dev/sda2";
        stub.on_prefix("lsblk -d "s, {.output = R"({"blockdevices":[{"name":"/dev/sda2","type":"part","partuuid":"9A1B-02"}]})"s});
        CHECK(cachyos::installer::steps::encrypt_swap(ctx).empty());
        CHECK_EQ(gucc::file_utils::read_whole_file(crypttab), "swap PARTUUID=9a1b-02 /dev/urandom swap,cipher=aes-xts-plain64,size=512,sector-size=4096\n"sv);
        CHECK_EQ(fstab(), "UUID=root / ext4 defaults 0 1\n/dev/mapper/swap none swap defaults 0 0\n"sv);
    }
    SECTION("logical volume: the mapper name")
    {
        ctx.swap_device = "/dev/mapper/vg-swap";
        stub.on_prefix("lsblk -d "s, {.output = R"({"blockdevices":[{"name":"/dev/mapper/vg-swap","type":"lvm","partuuid":null}]})"s});
        CHECK(cachyos::installer::steps::encrypt_swap(ctx).empty());
        CHECK(gucc::file_utils::read_whole_file(crypttab).starts_with("swap /dev/mapper/vg-swap /dev/urandom swap,"sv));
    }
    SECTION("no persistent name: a warning, nothing is written")
    {
        ctx.swap_device = "/dev/sda2";
        SECTION("partition without PARTUUID")
        {
            stub.on_prefix("lsblk -d "s, {.output = R"({"blockdevices":[{"name":"/dev/sda2","type":"part","partuuid":null}]})"s});
        }
        SECTION("swapfile")
        {
            ctx.swap_device = (root / "swapfile").string();
            stub.on_prefix("lsblk -d "s, {.exit_code = 32});
        }
        CHECK_EQ(cachyos::installer::steps::encrypt_swap(ctx).size(), 1);
        CHECK_FALSE(fs::exists(crypttab));
        CHECK_EQ(fstab(), FSTAB);
    }
    fs::remove_all(root);
}
