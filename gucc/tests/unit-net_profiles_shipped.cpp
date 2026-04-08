#include "doctest_compatibility.h"

#include "gucc/file_utils.hpp"
#include "gucc/logger.hpp"
#include "gucc/package_list.hpp"
#include "gucc/package_profiles.hpp"

#include <algorithm>
#include <filesystem>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <fmt/compile.h>
#include <fmt/format.h>
#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

using namespace std::string_view_literals;

namespace {

// tests run from the repo root
auto shipped_net_profiles() -> gucc::package::NetProfileInfo {
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);

    const auto url = "file://" + (std::filesystem::current_path() / "net-profiles.toml").string();
    return {.net_profs_url = url, .net_profs_fallback_url = url, .net_profs_user_path = {}};
}

auto service_names(const std::vector<gucc::profile::ServiceEntry>& services) -> std::vector<std::string> {
    return services
        | std::ranges::views::transform(&gucc::profile::ServiceEntry::name)
        | std::ranges::to<std::vector<std::string>>();
}

}  // namespace

TEST_CASE("shipped net-profiles desktop packages")
{
    const auto info = shipped_net_profiles();

    SECTION("wayland-only desktops resolve their profile without xorg")
    {
        for (const auto& [desktop, marker] : {std::pair{"cosmic"sv, "cosmic-comp"sv},
                 std::pair{"niri"sv, "cachyos-niri-noctalia"sv},
                 std::pair{"mangowm"sv, "cachyos-mango-noctalia"sv}}) {
            CAPTURE(desktop);
            const auto pkgs = gucc::package::get_pkglist_desktop(desktop, info);
            REQUIRE(pkgs);
            CHECK(std::ranges::contains(*pkgs, marker));
            CHECK_FALSE(std::ranges::contains(*pkgs, "xorg-server"sv));
        }
    }
}

TEST_CASE("shipped net-profiles services")
{
    const auto info = shipped_net_profiles();

    SECTION("desktop units match calamares services-systemd.conf")
    {
        const auto base    = gucc::package::get_servicelist_base(false, info);
        const auto desktop = gucc::package::get_servicelist_desktop(info);
        REQUIRE(base);
        REQUIRE(desktop);

        auto names = service_names(*base);
        names.append_range(service_names(*desktop));
        std::ranges::sort(names);

        const std::vector<std::string> expected{
            "NetworkManager",
            "arch-update-tray.service",
            "arch-update.timer",
            "avahi-daemon",
            "bluetooth",
            "cups",
            "firewalld",
            "fstrim.timer",
            "pacman-init",
            "systemd-timesyncd",
            "vboxservice",
            "vmtoolsd",
            "vmware-vmblock-fuse",
        };
        CHECK_EQ(names, expected);
    }
    SECTION("server keeps sshd")
    {
        const auto base = gucc::package::get_servicelist_base(true, info);
        REQUIRE(base);
        CHECK(std::ranges::contains(*base, "sshd"sv, &gucc::profile::ServiceEntry::name));
    }
}

TEST_CASE("shipped netinstall icons are Tabler glyphs")
{
    const auto groups = gucc::package::get_netinstall_groups(shipped_net_profiles());
    REQUIRE(groups);
    const auto glyphs = gucc::file_utils::read_whole_file("gui/noctalia/Commons/IconsTabler.qml"sv);
    REQUIRE_FALSE(glyphs.empty());
    for (const auto& group : *groups | std::ranges::views::filter([](const auto& entry) { return !entry.icon.empty(); })) {
        CAPTURE(group.icon);
        CHECK(glyphs.contains(fmt::format(FMT_COMPILE("\"{}\": \"\\u{{"), group.icon)));
    }
}
