#include "doctest_compatibility.h"

#include "gucc/file_utils.hpp"
#include "gucc/logger.hpp"
#include "gucc/package_profiles.hpp"

#include <algorithm>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>
#include <string_view>

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

namespace fs = std::filesystem;
using namespace std::string_view_literals;

static constexpr auto VALID_PROFILE_TEST = R"(
[base-packages]
packages = ["a","b"]
)"sv;

static constexpr auto VALID_PROFILE_WITH_SERVICES_TEST = R"(
[base-packages]
packages = ["a","b"]
[services]
units = [
  { name = "NetworkManager", action = "enable", urgent = true },
  { name = "fstrim.timer", action = "enable" },
  { name = "pacman-init", action = "disable", urgent = true },
]
[services.desktop]
units = [
  { name = "bluetooth", action = "enable" },
  { name = "arch-update.timer", action = "enable", user = true },
]
)"sv;

static constexpr auto INVALID_PROFILE_TEST = R"(
[base-packages]
pacages = ["a,"b"]
[base-packages.desktop
package = c","d",f"]
[desktop.someprofile-1]
pacages = ["ca,"da","fa"
[desktop.someprofile-2]
packaes = ["cb","db",fb"]
)"sv;
static constexpr auto SPARSE_TEST = R"(
[services.desktop]
units = []
)"sv;

static constexpr auto NETINSTALL_TEST = R"(
[[netinstall.group]]
name = "KDE-Desktop"
description = "Plasma"
"description[de]" = "Plasma auf Deutsch"
"description[pt_BR]" = "Plasma em portugues"
desktop = "kde"
platform = "desktop"
selected = false
critical = true
expanded = true
immutable = true
noncheckable = true
packages = ["plasma-desktop"]

  [[netinstall.group.subgroup]]
  name = "Inherits"
  packages = ["kate"]

  [[netinstall.group.subgroup]]
  name = "Explicit"
  critical = false
  selected = true
  packages = ["kcalc"]

    [[netinstall.group.subgroup.subgroup]]
    name = "Nested"
    packages = ["ktorrent"]

[[netinstall.group]]
name = "Kernels"
description = "kernels"
hidden = true
kernels = true
icon = "cpu"
bundle = true
packages = ["linux-cachyos"]
)"sv;

TEST_CASE("package profiles test")
{
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) {
        // noop
    });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);

    SECTION("valid profile")
    {
        auto base_profs = gucc::profile::parse_base_profiles(VALID_PROFILE_TEST);
        REQUIRE(base_profs);
        REQUIRE_EQ(base_profs->base_packages, std::vector<std::string>{"a", "b"});
    }
    SECTION("valid profile with services")
    {
        auto base_profs = gucc::profile::parse_base_profiles(VALID_PROFILE_WITH_SERVICES_TEST);
        REQUIRE(base_profs);
        REQUIRE_EQ(base_profs->base_packages, std::vector<std::string>{"a", "b"});

        // Check base services
        REQUIRE_EQ(base_profs->base_services.size(), 3);
        REQUIRE_EQ(base_profs->base_services[0].name, "NetworkManager");
        REQUIRE_EQ(base_profs->base_services[0].action, gucc::profile::ServiceAction::Enable);
        REQUIRE_EQ(base_profs->base_services[0].is_user_service, false);
        REQUIRE_EQ(base_profs->base_services[0].is_urgent, true);
        REQUIRE_EQ(base_profs->base_services[1].name, "fstrim.timer");
        REQUIRE_EQ(base_profs->base_services[1].action, gucc::profile::ServiceAction::Enable);
        REQUIRE_EQ(base_profs->base_services[1].is_urgent, false);
        REQUIRE_EQ(base_profs->base_services[2].name, "pacman-init");
        REQUIRE_EQ(base_profs->base_services[2].action, gucc::profile::ServiceAction::Disable);
        REQUIRE_EQ(base_profs->base_services[2].is_urgent, true);

        // Check desktop services
        REQUIRE_EQ(base_profs->base_desktop_services.size(), 2);
        REQUIRE_EQ(base_profs->base_desktop_services[0].name, "bluetooth");
        REQUIRE_EQ(base_profs->base_desktop_services[0].action, gucc::profile::ServiceAction::Enable);
        REQUIRE_EQ(base_profs->base_desktop_services[0].is_user_service, false);
        REQUIRE_EQ(base_profs->base_desktop_services[1].name, "arch-update.timer");
        REQUIRE_EQ(base_profs->base_desktop_services[1].action, gucc::profile::ServiceAction::Enable);
        REQUIRE_EQ(base_profs->base_desktop_services[1].is_user_service, true);
    }
    SECTION("valid profile without services")
    {
        // Profiles without [services] sections should still parse fine with empty service vectors
        auto base_profs = gucc::profile::parse_base_profiles(VALID_PROFILE_TEST);
        REQUIRE(base_profs);
        REQUIRE(base_profs->base_services.empty());
        REQUIRE(base_profs->base_desktop_services.empty());
    }
    SECTION("invalid profile")
    {
        auto base_profs = gucc::profile::parse_base_profiles(INVALID_PROFILE_TEST);
        REQUIRE(!base_profs);

        REQUIRE(!gucc::profile::parse_netinstall_groups(INVALID_PROFILE_TEST));
    }
    SECTION("missing sections")
    {
        auto base_profs = gucc::profile::parse_base_profiles(SPARSE_TEST);
        REQUIRE(base_profs);
        REQUIRE(base_profs->base_packages.empty());
        REQUIRE(base_profs->base_services.empty());

        auto groups = gucc::profile::parse_netinstall_groups(SPARSE_TEST);
        REQUIRE(groups);
        REQUIRE(groups->empty());
    }
    SECTION("empty doc")
    {
        auto base_profs = gucc::profile::parse_base_profiles(""sv);
        REQUIRE(base_profs);
        REQUIRE(base_profs->base_packages.empty());

        auto groups = gucc::profile::parse_netinstall_groups(""sv);
        REQUIRE(groups);
        REQUIRE(groups->empty());
    }
    SECTION("table header without a key")
    {
        REQUIRE_FALSE(gucc::profile::parse_netinstall_groups("[[[netinstall]\n= 1\n"sv));
        REQUIRE_FALSE(gucc::profile::merge_net_profiles("a = 1\n"sv, "[ = 1\n"sv));
    }
}

TEST_CASE("netinstall group flags")
{
    const auto groups = gucc::profile::parse_netinstall_groups(NETINSTALL_TEST);
    REQUIRE(groups);
    REQUIRE_EQ(groups->size(), 2);
    const auto& kde = (*groups)[0];

    SECTION("calamares flags")
    {
        CHECK_EQ(kde.desktop, "kde");
        CHECK_EQ(kde.platform, "desktop");
        CHECK(kde.critical);
        CHECK(kde.expanded);
        CHECK(kde.immutable);
        CHECK(kde.noncheckable);
        CHECK_FALSE(kde.hidden);
        CHECK_FALSE(kde.kernels);
        CHECK_EQ(kde.packages, std::vector<std::string>{"plasma-desktop"});
    }
    SECTION("defaults")
    {
        const auto& kernels = (*groups)[1];
        CHECK_EQ(kernels.platform, "any");
        CHECK(kernels.hidden);
        CHECK(kernels.kernels);
        CHECK(kernels.is_bundle);
        CHECK_EQ(kernels.icon, "cpu");
        CHECK_FALSE(kernels.selected);
        CHECK_FALSE(kernels.critical);
        CHECK_FALSE(kernels.expanded);
        CHECK(kernels.descriptions.empty());
        CHECK(kde.subgroups[0].platform == "any");
        CHECK_FALSE(kde.subgroups[0].expanded);
    }
    SECTION("critical and selected inherit unless set")
    {
        REQUIRE_EQ(kde.subgroups.size(), 2);
        const auto& inherits = kde.subgroups[0];
        const auto& explicit_sub = kde.subgroups[1];
        CHECK(inherits.critical);
        CHECK_FALSE(inherits.selected);
        CHECK_FALSE(explicit_sub.critical);
        CHECK(explicit_sub.selected);
        REQUIRE_EQ(explicit_sub.subgroups.size(), 1);
        CHECK_FALSE(explicit_sub.subgroups[0].critical);
        CHECK(explicit_sub.subgroups[0].selected);
    }
    SECTION("translated descriptions")
    {
        CHECK_EQ(kde.description, "Plasma");
        const std::vector<std::pair<std::string, std::string>> expected{{"de", "Plasma auf Deutsch"}, {"pt_BR", "Plasma em portugues"}};
        auto descriptions = kde.descriptions;
        std::ranges::sort(descriptions);
        CHECK_EQ(descriptions, expected);
    }
}
