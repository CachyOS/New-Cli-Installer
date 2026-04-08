#include "doctest_compatibility.h"

#include "gucc/logger.hpp"
#include "gucc/package_list.hpp"
#include "gucc/package_profiles.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <random>
#include <string_view>
#include <vector>

#include <fmt/format.h>
#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

using namespace std::string_view_literals;

namespace {

static constexpr auto VENDORED = R"(
schema = 2

[base-packages]
packages = ["base", "base-devel"]

[services]
units = [
  { name = "NetworkManager", action = "enable" },
]

[[netinstall.group]]
name = "Gaming"
description = "vendored gaming"
selected = false
packages = ["steam"]

  [[netinstall.group.subgroup]]
  name = "Gaming Extras"
  packages = ["lutris"]

[[netinstall.group]]
name = "Common"
description = "vendored common"
critical = true
packages = ["base"]

[[netinstall.group]]
name = "KDE-Desktop"
desktop = "kde"
packages = ["plasma-desktop", "konsole"]
)"sv;

// pre-netinstall schema, as on GitHub master
static constexpr auto LEGACY_FETCHED = R"(
[base-packages]
packages = ["base", "base-devel", "networkmanager"]

[desktop.kde]
packages = ["plasma-desktop", "legacy-only"]
)"sv;

auto group_named(const std::vector<gucc::profile::NetinstallGroup>& groups, std::string_view name) -> const gucc::profile::NetinstallGroup* {
    const auto found = std::ranges::find(groups, name, &gucc::profile::NetinstallGroup::name);
    return found == groups.end() ? nullptr : &*found;
}

struct TempFile final {
    explicit TempFile(std::string_view content) : path{std::filesystem::temp_directory_path() / fmt::format("gucc-net_profiles_merge-{}.toml", std::random_device{}())} {
        std::ofstream{path} << content;
    }
    TempFile(const TempFile&)            = delete;
    TempFile& operator=(const TempFile&) = delete;
    ~TempFile() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    [[nodiscard]] auto url() const -> std::string { return fmt::format("file://{}", path.string()); }
    std::filesystem::path path;
};

}  // namespace

TEST_CASE("merge net profiles")
{
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) {
        // noop
    });
    auto logger = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);

    SECTION("scalar")
    {

        static constexpr auto LOWER_SCALAR = R"(
            [netinstall]
            enabled = false
        )"sv;
        static constexpr auto HIGHER_SCALAR = R"(
            [netinstall]
            enabled = true
        )"sv;
        auto merged = gucc::profile::merge_net_profiles(LOWER_SCALAR, HIGHER_SCALAR);
        REQUIRE(merged);
        REQUIRE(merged->find("enabled = true") != std::string::npos);
        REQUIRE(merged->find("enabled = false") == std::string::npos);
    }
    SECTION("array replace no concat")
    {
        static constexpr auto HIGHER = R"(
            [base-packages]
            packages = ["base", "linux-firmware"]
        )"sv;

        auto merged = gucc::profile::merge_net_profiles(VENDORED, HIGHER);
        REQUIRE(merged);

        auto base_profs = gucc::profile::parse_base_profiles(*merged);
        REQUIRE(base_profs);
        REQUIRE_EQ(base_profs->base_packages, std::vector<std::string>{"base", "linux-firmware"});
        REQUIRE_EQ(base_profs->base_services.size(), 1);
    }
    SECTION("merge add table")
    {
        static constexpr auto HIGHER = R"(
            [services.desktop]
            units = [{ name = "bluetooth", action = "enable" }]
        )"sv;

        auto merged = gucc::profile::merge_net_profiles(VENDORED, HIGHER);
        REQUIRE(merged);

        auto base_profs = gucc::profile::parse_base_profiles(*merged);
        REQUIRE(base_profs);
        REQUIRE_EQ(base_profs->base_packages, std::vector<std::string>{"base", "base-devel"});
        REQUIRE_EQ(base_profs->base_services.size(), 1);
        REQUIRE_EQ(base_profs->base_desktop_services.size(), 1);
    }
    SECTION("group&subgroup replace")
    {
        static constexpr auto HIGHER = R"(
            [[netinstall.group]]
            name = "Gaming"
            description = "user gaming override"
            selected = true
            packages = ["steam", "heroic"]

              [[netinstall.group.subgroup]]
              name = "Gaming Extras User"
              packages = ["bottles"]

            [[netinstall.group]]
            name = "Extra"
            description = "brand new group"
            packages = ["htop"]
        )"sv;

        auto merged = gucc::profile::merge_net_profiles(VENDORED, HIGHER);
        REQUIRE(merged);

        auto groups = gucc::profile::parse_netinstall_groups(*merged);
        REQUIRE(groups);
        REQUIRE_EQ(groups->size(), 4);

        const auto& gaming = (*groups)[0];
        REQUIRE_EQ(gaming.name, "Gaming");
        REQUIRE_EQ(gaming.description, "user gaming override");
        REQUIRE_EQ(gaming.selected, true);
        REQUIRE_EQ(gaming.packages, std::vector<std::string>{"steam", "heroic"});
        REQUIRE_EQ(gaming.subgroups.size(), 1);
        REQUIRE_EQ(gaming.subgroups[0].name, "Gaming Extras User");
        REQUIRE_EQ(gaming.subgroups[0].packages, std::vector<std::string>{"bottles"});

        const auto& common = (*groups)[1];
        REQUIRE_EQ(common.name, "Common");
        REQUIRE_EQ(common.description, "vendored common");
        REQUIRE_EQ(common.critical, true);

        const auto& extra = (*groups)[3];
        REQUIRE_EQ(extra.name, "Extra");
        REQUIRE_EQ(extra.packages, std::vector<std::string>{"htop"});
    }
    SECTION("empty hi")
    {
        auto merged = gucc::profile::merge_net_profiles(VENDORED, ""sv);
        REQUIRE(merged);
        REQUIRE_EQ(*merged, std::string{VENDORED});
    }
    SECTION("empty lo")
    {
        auto merged = gucc::profile::merge_net_profiles(""sv, VENDORED);
        REQUIRE(merged);

        auto base_profs = gucc::profile::parse_base_profiles(*merged);
        REQUIRE(base_profs);
        REQUIRE_EQ(base_profs->base_packages, std::vector<std::string>{"base", "base-devel"});
    }
    SECTION("invalid documents do not merge")
    {
        static constexpr auto INVALID = R"(
            [base-packages
            packages = "a" "b"
        )"sv;

        auto merged_bad_lower = gucc::profile::merge_net_profiles(INVALID, VENDORED);
        REQUIRE(!merged_bad_lower);

        auto merged_bad_higher = gucc::profile::merge_net_profiles(VENDORED, INVALID);
        REQUIRE(!merged_bad_higher);
    }
    SECTION("merged doc keeps multi-line strings intact")
    {
        static constexpr auto TRICKY = "a = \"\"\"h\n'''\"\"\"\nb = \"\"\"\n\n\"\"\"\n"sv;
        const auto merged            = gucc::profile::merge_net_profiles(TRICKY, "c = 1\n"sv);
        REQUIRE(merged);
        const auto again = gucc::profile::merge_net_profiles(*merged, "d = 1\n"sv);
        REQUIRE(again);
        CHECK(again->contains(R"(a = "h\n'''")"));
        CHECK(again->contains(R"(b = "\n")"));
    }
    SECTION("arrays of nan and INT64_MIN serialize")
    {
        const auto merged = gucc::profile::merge_net_profiles("s = [nan, -inf, -9223372036854775808]\n"sv, "b = 1\n"sv);
        REQUIRE(merged);
        REQUIRE(gucc::profile::merge_net_profiles(*merged, "c = 1\n"sv));
    }
    SECTION("3 layer")
    {
        static constexpr auto FETCHED = R"(
            [base-packages]
            packages = ["base", "curl"]

            [[netinstall.group]]
            name = "Common"
            description = "fetched common override"
            critical = true
            packages = ["base", "curl"]
        )"sv;

        static constexpr auto USER = R"(
            [[netinstall.group]]
            name = "KDE-Desktop"
            desktop = "kde"
            packages = ["plasma-desktop", "kate"]
        )"sv;

        auto merged = gucc::profile::load_layered_net_profiles({VENDORED, FETCHED, USER});
        REQUIRE(merged);

        auto base_profs = gucc::profile::parse_base_profiles(*merged);
        REQUIRE(base_profs);
        REQUIRE_EQ(base_profs->base_packages, std::vector<std::string>{"base", "curl"});

        auto groups = gucc::profile::parse_netinstall_groups(*merged);
        REQUIRE(groups);
        const auto* common = group_named(*groups, "Common"sv);
        REQUIRE(common != nullptr);
        REQUIRE_EQ(common->description, "fetched common override");
        REQUIRE_EQ(common->packages, std::vector<std::string>{"base", "curl"});

        const auto* kde = group_named(*groups, "KDE-Desktop"sv);
        REQUIRE(kde != nullptr);
        REQUIRE_EQ(kde->packages, std::vector<std::string>{"plasma-desktop", "kate"});

        const auto* gaming = group_named(*groups, "Gaming"sv);
        REQUIRE(gaming != nullptr);
        REQUIRE_EQ(gaming->packages, std::vector<std::string>{"steam"});
    }
    SECTION("skipped layers single source unchanged")
    {
        auto merged = gucc::profile::load_layered_net_profiles({""sv, VENDORED, ""sv});
        REQUIRE(merged);

        auto base_profs = gucc::profile::parse_base_profiles(*merged);
        REQUIRE(base_profs);
        REQUIRE_EQ(base_profs->base_packages, std::vector<std::string>{"base", "base-devel"});

        auto direct_base_profs = gucc::profile::parse_base_profiles(VENDORED);
        REQUIRE(direct_base_profs);
        REQUIRE_EQ(base_profs->base_packages, direct_base_profs->base_packages);
    }
    SECTION("empty list")
    {
        auto merged = gucc::profile::load_layered_net_profiles({});
        REQUIRE(!merged);
    }
    SECTION("merged doc with overridden desktop group")
    {
        static constexpr auto USER_OVERRIDE = R"(
            [[netinstall.group]]
            name = "KDE-Desktop"
            desktop = "kde"
            packages = ["plasma-desktop", "sddm", "kate"]
        )"sv;

        auto merged = gucc::profile::load_layered_net_profiles({VENDORED, USER_OVERRIDE});
        REQUIRE(merged);

        const TempFile file{*merged};
        const gucc::package::NetProfileInfo info{
            .net_profs_url          = file.url(),
            .net_profs_fallback_url = file.url(),
        };

        auto pkgs = gucc::package::get_pkglist_desktop("kde"sv, info);
        REQUIRE(pkgs);
        REQUIRE_EQ(*pkgs, std::vector<std::string>{"plasma-desktop", "sddm", "kate"});
    }
}

TEST_CASE("legacy fetched net profiles")
{
    std::vector<std::string> warnings;
    auto capture = std::make_shared<spdlog::sinks::callback_sink_mt>([&warnings](const spdlog::details::log_msg& msg) {
        if (msg.level == spdlog::level::warn) {
            warnings.emplace_back(msg.payload.begin(), msg.payload.end());
        }
    });
    auto logger = std::make_shared<spdlog::logger>("default", capture);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);

    const TempFile vendored{VENDORED};
    const TempFile fetched{LEGACY_FETCHED};
    const gucc::package::NetProfileInfo info{
        .net_profs_url          = fetched.url(),
        .net_profs_fallback_url = vendored.url(),
    };

    SECTION("schema is read from the doc")
    {
        CHECK_EQ(gucc::profile::net_profiles_schema(VENDORED), gucc::profile::kNetProfilesSchema);
        CHECK_EQ(gucc::profile::net_profiles_schema(LEGACY_FETCHED), 0);
        CHECK_EQ(gucc::profile::net_profiles_schema("[ = 1\n"sv), 0);
    }
    SECTION("the vendored groups are used")
    {
        const auto groups = gucc::package::get_netinstall_groups(info);
        REQUIRE(groups);
        REQUIRE_EQ(groups->size(), 3);
        CHECK(group_named(*groups, "Gaming"sv) != nullptr);
        CHECK(group_named(*groups, "Common"sv) != nullptr);
    }
    SECTION("nothing of the old layer is merged")
    {
        const auto base = gucc::package::get_pkglist_base({}, "ext4"sv, true, info);
        REQUIRE(base);
        CHECK_FALSE(std::ranges::contains(*base, "networkmanager"sv));
        const auto pkgs = gucc::package::get_pkglist_desktop("kde"sv, info);
        REQUIRE(pkgs);
        CHECK_EQ(*pkgs, std::vector<std::string>{"plasma-desktop", "konsole"});
    }
    SECTION("one warning names the rejected layer")
    {
        REQUIRE(gucc::package::get_netinstall_groups(info));
        REQUIRE_EQ(warnings.size(), 1);
        CHECK(warnings[0].contains("ignoring fetched layer"));
    }
}
