#include "doctest_compatibility.h"

#include "cachyos/installer_data.hpp"
#include "cachyos/package_resolution.hpp"

// import gucc
#include "gucc/file_utils.hpp"
#include "gucc/package_profiles.hpp"
#include "gucc/string_utils.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

using namespace std::string_literals;
using namespace std::string_view_literals;

using cachyos::installer::PackageSelection;
using cachyos::installer::resolve_package_set;
using gucc::profile::NetinstallGroup;

namespace {

using Packages = std::vector<std::string>;

[[nodiscard]] auto sample_groups() -> std::vector<NetinstallGroup> {
    return {
        {.name = "Required", .selected = true, .hidden = true, .critical = true, .packages = {"cachyos-keyring"}},
        {.name = "Kernels", .platform = "desktop", .selected = true, .hidden = true, .critical = true, .kernels = true, .packages = {"linux-cachyos", "linux-cachyos-headers"}},
        {.name = "Handheld", .platform = "handheld", .selected = true, .critical = true, .packages = {"cachyos-handheld"}},
        {.name = "Shell", .selected = true, .packages = {"cachyos-zsh-config"}},
        {.name = "Common", .selected = true, .critical = true, .packages = {}, .subgroups = {
            {.name = "Network", .selected = true, .critical = true, .packages = {"networkmanager", "iwd"}},
            {.name = "firewall", .platform = "desktop", .selected = true, .critical = true, .packages = {"ufw"}},
            {.name = "Hidden helper", .selected = true, .hidden = true, .critical = true, .packages = {"hidden-helper"}},
        }},
        {.name = "KDE", .desktop = "kde", .critical = true, .packages = {"plasma-desktop", "iwd"}, .subgroups = {
            {.name = "KDE Apps", .packages = {"kate"}},
        }},
        {.name = "GNOME", .desktop = "gnome", .critical = true, .packages = {"gnome-shell"}},
        {.name = "Firefox", .selected = true, .packages = {"firefox", "firefox-i18n-$LOCALE", "cachyos-zsh-config"}},
        {.name = "Extra", .critical = true, .packages = {"htop"}, .subgroups = {{.name = "Extra Sub", .critical = true, .packages = {"btop"}}}},
        {.name = "Server base", .platform = "server", .selected = true, .hidden = true, .critical = true, .packages = {"openssh"}},
    };
}

[[nodiscard]] auto desktop_selection() -> PackageSelection {
    return {.platform = "desktop", .locale = "en_US.UTF-8", .desktop = "kde"};
}

}  // namespace

TEST_CASE("resolve_package_set")
{
    const auto groups = sample_groups();
    auto selection    = desktop_selection();

    SECTION("defaults with the desktop group split by criticality")
    {
        const auto resolved = resolve_package_set(groups, selection);
        CHECK_EQ(resolved.kernels, Packages{"linux-cachyos", "linux-cachyos-headers"});
        CHECK_EQ(resolved.critical, Packages{"cachyos-keyring", "networkmanager", "iwd", "ufw", "hidden-helper", "plasma-desktop"});
        CHECK_EQ(resolved.optional, Packages{"cachyos-zsh-config", "kate", "firefox"});
        CHECK(resolved.unknown_groups.empty());
    }
    SECTION("platform filter")
    {
        selection.platform  = "handheld";
        const auto resolved = resolve_package_set(groups, selection);
        CHECK(resolved.kernels.empty());
        CHECK(std::ranges::contains(resolved.critical, "cachyos-handheld"sv));
        CHECK_FALSE(std::ranges::contains(resolved.critical, "ufw"sv));
        CHECK_FALSE(std::ranges::contains(resolved.critical, "openssh"sv));
    }
    SECTION("hidden groups ignore toggles and follow their visible parent")
    {
        selection.netinstall_groups = {"!Required", "!Hidden helper"};
        CHECK(std::ranges::contains(resolve_package_set(groups, selection).critical, "cachyos-keyring"sv));
        CHECK(std::ranges::contains(resolve_package_set(groups, selection).critical, "hidden-helper"sv));

        selection.netinstall_groups = {"!Common"};
        const auto resolved         = resolve_package_set(groups, selection);
        CHECK_FALSE(std::ranges::contains(resolved.critical, "hidden-helper"sv));
        CHECK_FALSE(std::ranges::contains(resolved.critical, "networkmanager"sv));
        CHECK(std::ranges::contains(resolved.critical, "cachyos-keyring"sv));
    }
    SECTION("desktop id picks exactly one desktop group")
    {
        selection.desktop           = "gnome";
        selection.netinstall_groups = {"KDE"};
        const auto resolved         = resolve_package_set(groups, selection);
        CHECK(std::ranges::contains(resolved.critical, "gnome-shell"sv));
        CHECK_FALSE(std::ranges::contains(resolved.critical, "plasma-desktop"sv));
        CHECK_FALSE(std::ranges::contains(resolved.optional, "kate"sv));
    }
    SECTION("no desktop leaves every desktop group off")
    {
        selection.desktop   = "";
        const auto resolved = resolve_package_set(groups, selection);
        CHECK_FALSE(std::ranges::contains(resolved.critical, "plasma-desktop"sv));
        CHECK_FALSE(std::ranges::contains(resolved.critical, "gnome-shell"sv));
    }
    SECTION("toggles add, remove and reach subgroups")
    {
        selection.netinstall_groups = {"!Shell", "Extra", "!KDE Apps", "Nope"};
        const auto resolved         = resolve_package_set(groups, selection);
        CHECK(std::ranges::contains(resolved.critical, "htop"sv));
        CHECK(std::ranges::contains(resolved.critical, "btop"sv));
        CHECK_FALSE(std::ranges::contains(resolved.optional, "kate"sv));
        // still listed by Firefox
        CHECK(std::ranges::contains(resolved.optional, "cachyos-zsh-config"sv));
        CHECK_EQ(resolved.unknown_groups, Packages{"Nope"});

        selection.netinstall_groups = {"!Shell", "!Firefox"};
        CHECK_FALSE(std::ranges::contains(resolve_package_set(groups, selection).optional, "cachyos-zsh-config"sv));
    }
    SECTION("last toggle wins")
    {
        selection.netinstall_groups = {"!Shell", "Shell"};
        CHECK(std::ranges::contains(resolve_package_set(groups, selection).optional, "cachyos-zsh-config"sv));
    }
    SECTION("excluded packages are dropped everywhere")
    {
        selection.excluded_packages = {"iwd", "firefox", "linux-cachyos-headers"};
        const auto resolved         = resolve_package_set(groups, selection);
        CHECK_FALSE(std::ranges::contains(resolved.critical, "iwd"sv));
        CHECK_FALSE(std::ranges::contains(resolved.optional, "firefox"sv));
        CHECK_EQ(resolved.kernels, Packages{"linux-cachyos"});
    }
    SECTION("$LOCALE")
    {
        selection.locale = "de_DE.UTF-8";
        CHECK(std::ranges::contains(resolve_package_set(groups, selection).optional, "firefox-i18n-de"sv));
        selection.locale = "en_GB.UTF-8";
        CHECK_FALSE(std::ranges::any_of(resolve_package_set(groups, selection).optional, [](std::string_view pkg) { return pkg.starts_with("firefox-i18n"); }));
        selection.locale = "pt_BR.UTF-8";
        CHECK(std::ranges::contains(resolve_package_set(groups, selection).optional, "firefox-i18n-pt"sv));

        CHECK_EQ(cachyos::installer::locale_language("ca_ES.UTF-8@valencia"), "ca");
        CHECK_EQ(cachyos::installer::locale_language("C.UTF-8"), "en");
        CHECK_EQ(cachyos::installer::locale_language(""), "en");
    }
    SECTION("kernel override")
    {
        selection.kernel = "linux-cachyos-bore";
        CHECK_EQ(resolve_package_set(groups, selection).kernels,
            Packages{"linux-cachyos-bore", "linux-cachyos-bore-headers", "linux-cachyos-lts", "linux-cachyos-lts-headers"});

        selection.kernel = "linux-cachyos-lts linux-cachyos";
        CHECK_EQ(resolve_package_set(groups, selection).kernels,
            Packages{"linux-cachyos-lts", "linux-cachyos-lts-headers", "linux-cachyos", "linux-cachyos-headers"});

        selection.kernel            = "linux-cachyos";
        selection.excluded_packages = {"linux-cachyos-lts"};
        CHECK_EQ(resolve_package_set(groups, selection).kernels, Packages{"linux-cachyos", "linux-cachyos-headers"});
    }
    SECTION("server takes no visible defaults and keeps its kernel")
    {
        selection = {.platform = "server", .netinstall_groups = {"Extra"}, .kernel = "linux-cachyos-server"};
        const auto resolved = resolve_package_set(groups, selection);
        CHECK_EQ(resolved.kernels, Packages{"linux-cachyos-server", "linux-cachyos-server-headers"});
        CHECK_EQ(resolved.critical, Packages{"cachyos-keyring", "htop", "btop", "openssh"});
        CHECK(resolved.optional.empty());
    }
    SECTION("each package once, in its first list")
    {
        const std::vector<NetinstallGroup> dupes{
            {.name = "A", .selected = true, .packages = {"x", "y", "x"}},
            {.name = "B", .selected = true, .critical = true, .packages = {"y", "z", "z"}},
            {.name = "K", .selected = true, .hidden = true, .kernels = true, .packages = {"k", "k"}},
            {.name = "C", .selected = true, .critical = true, .packages = {"k"}},
        };
        const auto resolved = resolve_package_set(dupes, {.locale = "en_US.UTF-8"});
        CHECK_EQ(resolved.kernels, Packages{"k"});
        CHECK_EQ(resolved.critical, Packages{"y", "z"});
        CHECK_EQ(resolved.optional, Packages{"x"});
    }
}

TEST_CASE("vendored net-profiles.toml")
{
    // tests run from the repo root
    const auto groups = gucc::profile::parse_netinstall_groups(gucc::file_utils::read_whole_file("net-profiles.toml"sv));
    REQUIRE(groups);

    SECTION("every offered desktop has a group")
    {
        for (const auto desktop : cachyos::installer::data::available_desktops) {
            CAPTURE(desktop);
            CHECK(std::ranges::contains(*groups, desktop, &NetinstallGroup::desktop));
        }
    }
    SECTION("kde defaults match the netinstall.yaml fixture")
    {
        const auto fixture  = gucc::file_utils::read_whole_file("installer-lib/tests/data/netinstall-kde-en.txt"sv);
        Packages kernels;
        Packages critical;
        Packages optional;
        for (const auto line : gucc::utils::make_split_view(fixture) | std::ranges::views::filter([](std::string_view row) { return !row.starts_with('#'); })) {
            const auto space = line.find(' ');
            REQUIRE(space != std::string_view::npos);
            const auto kind = line.substr(0, space);
            auto& out       = kind == "kernels"sv ? kernels : kind == "critical"sv ? critical : optional;
            out.emplace_back(line.substr(space + 1));
        }
        REQUIRE_FALSE(critical.empty());

        const auto resolved = resolve_package_set(*groups, desktop_selection());
        CHECK_EQ(resolved.kernels, kernels);
        CHECK_EQ(resolved.critical, critical);
        CHECK_EQ(resolved.optional, optional);
    }
}
