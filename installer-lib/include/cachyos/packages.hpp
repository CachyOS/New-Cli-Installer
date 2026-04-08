#ifndef CACHYOS_INSTALLER_PACKAGES_HPP
#define CACHYOS_INSTALLER_PACKAGES_HPP

#include "cachyos/export.hpp"

#include "cachyos/package_resolution.hpp"
#include "cachyos/types.hpp"

#include <expected>     // for expected
#include <string>       // for string
#include <string_view>  // for string_view
#include <vector>       // for vector

CACHYOS_INSTALLER_EXPORT_BEGIN

namespace cachyos::installer {

/// The selection every frontend resolves through: platform from server mode or /etc/edition-tag.
[[nodiscard]] auto package_selection(const InstallContext& ctx, std::string_view locale) noexcept
    -> PackageSelection;

/// Installs the pacstrap set plus the resolved kernels.
[[nodiscard]] auto install_base(const InstallContext& ctx) noexcept
    -> std::expected<void, std::string>;

/// Netinstall pass: @p extra with the resolved critical set in one transaction (a failure aborts),
/// then the optional set minus what the repos lack (a failure only warns).
[[nodiscard]] auto install_netinstall(std::vector<std::string> extra, std::string_view locale, const InstallContext& ctx) noexcept
    -> std::expected<void, std::string>;

/// Configure plymouth (when installed) and enable desktop systemd services.
[[nodiscard]] auto configure_desktop_extras(const InstallContext& ctx) noexcept
    -> std::expected<void, std::string>;

/// Installs an arbitrary set of packages into the target system.
[[nodiscard]] auto install_packages(const std::vector<std::string>& packages,
    std::string_view mountpoint, bool hostcache) noexcept
    -> std::expected<void, std::string>;

/// Removes packages from the target system.
[[nodiscard]] auto remove_packages(const std::vector<std::string>& packages,
    std::string_view mountpoint) noexcept
    -> std::expected<void, std::string>;

/// Enables systemd services on the installed system.
[[nodiscard]] auto enable_services(const InstallContext& ctx) noexcept
    -> std::expected<void, std::string>;

/// The server-profiles document @p ctx points at, profiles in `profile_order`.
[[nodiscard]] auto fetch_server_profiles(const InstallContext& ctx) noexcept
    -> std::expected<gucc::profile::ServerProfiles, std::string>;

/// Fetch and parse @p ctx.server_profile into context
[[nodiscard]] auto init_server_profile(InstallContext& ctx) noexcept
    -> std::expected<void, std::string>;

}  // namespace cachyos::installer

CACHYOS_INSTALLER_EXPORT_END

#endif  // CACHYOS_INSTALLER_PACKAGES_HPP
