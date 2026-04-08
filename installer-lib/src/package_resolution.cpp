#include "cachyos/package_resolution.hpp"

// import gucc
#include "gucc/string_utils.hpp"

#include <algorithm>    // for ranges::contains, ranges::find
#include <array>        // for array
#include <cctype>       // for tolower
#include <optional>     // for optional
#include <ranges>       // for ranges::*
#include <string>       // for string
#include <string_view>  // for string_view
#include <utility>      // for move
#include <vector>       // for vector

#include <fmt/compile.h>
#include <fmt/format.h>

namespace {

using namespace std::string_view_literals;

using cachyos::installer::PackageSelection;
using cachyos::installer::ResolvedPackages;
using gucc::profile::NetinstallGroup;

// Calamares pacstrap.conf: something to boot when the chosen kernel breaks
constexpr auto kFallbackKernel = "linux-cachyos-lts"sv;

auto override_kernels(const PackageSelection& selection) noexcept -> std::vector<std::string> {
    auto kernels = gucc::utils::make_split_view(selection.kernel, ' ')
        | std::ranges::to<std::vector<std::string>>();
    if (selection.platform != "server"sv && !std::ranges::contains(kernels, kFallbackKernel)
        && !std::ranges::contains(selection.excluded_packages, kFallbackKernel)) {
        kernels.emplace_back(kFallbackKernel);
    }
    return kernels
        | std::ranges::views::transform([](const std::string& kernel) {
              return std::array{kernel, fmt::format(FMT_COMPILE("{}-headers"), kernel)};
          })
        | std::ranges::views::join
        | std::ranges::to<std::vector<std::string>>();
}

// last toggle wins
auto toggle_of(const PackageSelection& selection, std::string_view name) noexcept -> std::optional<bool> {
    std::optional<bool> state;
    for (std::string_view toggle : selection.netinstall_groups) {
        const bool off = toggle.starts_with('!');
        if (off) {
            toggle.remove_prefix(1);
        }
        if (toggle == name) {
            state = !off;
        }
    }
    return state;
}

// Calamares packages/main.py subst_locale: `en` drops the package instead
auto substitute_locale(std::string_view package, std::string_view language) noexcept -> std::optional<std::string> {
    if (!package.contains("LOCALE"sv)) {
        return std::string{package};
    }
    if (language == "en"sv) {
        return std::nullopt;
    }
    std::string name{package};
    for (const auto token : {"${LOCALE}"sv, "$LOCALE"sv}) {
        for (auto pos = name.find(token); pos != std::string::npos; pos = name.find(token, pos + language.size())) {
            name.replace(pos, token.size(), language);
        }
    }
    return name;
}

struct Walker {
    const PackageSelection& selection;
    std::string language;
    bool takes_defaults;
    bool kernel_override;
    ResolvedPackages raw{};

    // forced: an ancestor's toggle or desktop choice; visible_on: the nearest visible ancestor's state
    void visit(const NetinstallGroup& group, std::optional<bool> forced, bool visible_on) noexcept {
        if (group.platform != "any"sv && group.platform != selection.platform) {
            return;
        }
        if (!group.desktop.empty()) {
            forced = group.desktop == selection.desktop;
        } else if (const auto toggle = toggle_of(selection, group.name); toggle && !group.hidden) {
            forced = toggle;
        }
        const bool on = group.hidden
            ? group.selected && visible_on
            : forced.value_or(takes_defaults && group.selected);

        if (on && group.kernels) {
            if (!kernel_override) {
                raw.kernels.append_range(group.packages);
            }
        } else if (on) {
            auto& out = group.critical ? raw.critical : raw.optional;
            for (const auto& package : group.packages) {
                if (auto name = substitute_locale(package, language)) {
                    out.emplace_back(std::move(*name));
                }
            }
        }
        for (const auto& sub : group.subgroups) {
            visit(sub, forced, group.hidden ? visible_on : on);
        }
    }
};

auto has_group(const std::vector<NetinstallGroup>& groups, std::string_view name) noexcept -> bool {
    return std::ranges::any_of(groups, [name](const NetinstallGroup& group) {
        return group.name == name || has_group(group.subgroups, name);
    });
}

// first occurrence in @p list, and in none of @p earlier
auto unique_after(const std::vector<std::string>& list, std::initializer_list<const std::vector<std::string>*> earlier,
    const std::vector<std::string>& excluded) noexcept -> std::vector<std::string> {
    return list
        | std::ranges::views::enumerate
        | std::ranges::views::filter([&](const auto& entry) {
              const auto& [index, name] = entry;
              return std::ranges::find(list, name) - list.begin() == index
                  && !std::ranges::contains(excluded, name)
                  && std::ranges::none_of(earlier, [&name](const auto* other) { return std::ranges::contains(*other, name); });
          })
        | std::ranges::views::values
        | std::ranges::to<std::vector<std::string>>();
}

}  // namespace

namespace cachyos::installer {

auto locale_language(std::string_view locale) noexcept -> std::string {
    auto language = locale.substr(0, locale.find_first_of("_.@"sv))
        | std::ranges::views::transform([](char chr) { return static_cast<char>(std::tolower(static_cast<unsigned char>(chr))); })
        | std::ranges::to<std::string>();
    // QLocale maps an unset or POSIX locale to English
    if (language.empty() || language == "c"sv || language == "posix"sv) {
        return "en";
    }
    return language;
}

auto resolve_package_set(const std::vector<gucc::profile::NetinstallGroup>& groups,
    const PackageSelection& selection) noexcept -> ResolvedPackages {
    Walker walker{
        .selection       = selection,
        .language        = locale_language(selection.locale),
        .takes_defaults  = selection.platform != "server"sv,
        .kernel_override = !selection.kernel.empty(),
    };
    for (const auto& group : groups) {
        walker.visit(group, std::nullopt, true);
    }
    if (walker.kernel_override) {
        walker.raw.kernels = override_kernels(selection);
    }

    const auto& raw = walker.raw;
    ResolvedPackages resolved{};
    resolved.kernels        = unique_after(raw.kernels, {}, selection.excluded_packages);
    resolved.critical       = unique_after(raw.critical, {&resolved.kernels}, selection.excluded_packages);
    resolved.optional       = unique_after(raw.optional, {&resolved.kernels, &resolved.critical}, selection.excluded_packages);
    resolved.unknown_groups = selection.netinstall_groups
        | std::ranges::views::transform([](std::string_view toggle) { return toggle.starts_with('!') ? toggle.substr(1) : toggle; })
        | std::ranges::views::filter([&groups](std::string_view name) { return !has_group(groups, name); })
        | std::ranges::to<std::vector<std::string>>();
    return resolved;
}

}  // namespace cachyos::installer
