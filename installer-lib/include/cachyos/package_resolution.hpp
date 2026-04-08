#ifndef CACHYOS_INSTALLER_PACKAGE_RESOLUTION_HPP
#define CACHYOS_INSTALLER_PACKAGE_RESOLUTION_HPP

#include "cachyos/export.hpp"

// import gucc
#include "gucc/package_profiles.hpp"

#include <string>       // for string
#include <string_view>  // for string_view
#include <vector>       // for vector

CACHYOS_INSTALLER_EXPORT_BEGIN

namespace cachyos::installer {

/// What the user picked; every frontend fills it the same way (see @ref package_selection).
struct PackageSelection {
    /// Calamares target platform: `desktop`, `handheld` or `server`. Groups match it or `any`.
    std::string platform{"desktop"};
    /// System locale, e.g. `de_DE.UTF-8`; its language replaces `$LOCALE` in package names.
    std::string locale;
    /// Desktop id; checks the group with that `desktop` key, every other desktop group stays off.
    std::string desktop;
    /// Toggles on top of the `selected` defaults: `name` checks a group, `!name` unchecks it,
    /// subgroups follow unless toggled themselves. Hidden and desktop groups ignore toggles.
    /// A `server` platform takes no visible defaults, only what is listed here.
    std::vector<std::string> netinstall_groups;
    std::vector<std::string> excluded_packages;
    /// Space-separated kernels; non-empty replaces the `kernels` group with `<k> <k>-headers`
    /// each, plus linux-cachyos-lts off the server platform.
    std::string kernel;
};

struct ResolvedPackages {
    /// Installed with the pacstrap set.
    std::vector<std::string> kernels;
    /// One transaction, a failure aborts the install.
    std::vector<std::string> critical;
    /// Best-effort, after @ref critical.
    std::vector<std::string> optional;
    /// Toggle names that match no group.
    std::vector<std::string> unknown_groups;
};

/// Calamares netinstall semantics; every package appears once, in its first list.
[[nodiscard]] auto resolve_package_set(const std::vector<gucc::profile::NetinstallGroup>& groups,
    const PackageSelection& selection) noexcept -> ResolvedPackages;

/// `$LOCALE` value Calamares derives from @p locale: lowercased language, `de_DE.UTF-8` -> `de`.
[[nodiscard]] auto locale_language(std::string_view locale) noexcept -> std::string;

}  // namespace cachyos::installer

CACHYOS_INSTALLER_EXPORT_END

#endif  // CACHYOS_INSTALLER_PACKAGE_RESOLUTION_HPP
