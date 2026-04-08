#include "cachyos/packages.hpp"
#include "cachyos/package_resolution.hpp"
#include "detail/result.hpp"

// import gucc
#include "gucc/display_manager.hpp"
#include "gucc/error.hpp"
#include "gucc/fetch_file.hpp"
#include "gucc/file_utils.hpp"
#include "gucc/firewall.hpp"
#include "gucc/fs_utils.hpp"
#include "gucc/initcpio.hpp"
#include "gucc/install.hpp"
#include "gucc/io_utils.hpp"
#include "gucc/package_list.hpp"
#include "gucc/package_profiles.hpp"
#include "gucc/pacman.hpp"
#include "gucc/plymouth.hpp"
#include "gucc/server_profiles.hpp"
#include "gucc/string_utils.hpp"
#include "gucc/systemd_services.hpp"

#include <algorithm>    // for ranges::find, ranges::contains
#include <expected>     // for unexpected
#include <filesystem>   // for exists
#include <string>       // for string
#include <string_view>  // for string_view
#include <utility>      // for move
#include <vector>       // for vector

#include <fmt/compile.h>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include <spdlog/spdlog.h>

using namespace std::string_view_literals;

namespace {

using cachyos::installer::InstallContext;

auto apply_service_action(const gucc::profile::ServiceEntry& service, std::string_view mountpoint) noexcept -> gucc::Result<void> {
    if (service.is_user_service) {
        return gucc::services::enable_user_systemd_service(service.name, mountpoint);
    } else if (service.action == gucc::profile::ServiceAction::Disable) {
        return gucc::services::disable_systemd_service(service.name, mountpoint);
    }
    return gucc::services::enable_systemd_service(service.name, mountpoint);
}

auto apply_services(const std::vector<gucc::profile::ServiceEntry>& services, std::string_view mountpoint) noexcept -> bool {
    for (const auto& entry : services) {
        if (!gucc::services::systemd_unit_exists(entry.name, mountpoint)) {
            // A service targeted for Disable is already effectively disabled
            // if its unit doesn't exist, then not an error condition
            if (entry.action == gucc::profile::ServiceAction::Disable) {
                spdlog::debug("service '{}' not present, skip disable", entry.name);
                continue;
            }
            if (entry.is_urgent) {
                spdlog::error("required service '{}': unit not found", entry.name);
            } else {
                spdlog::debug("skipping optional service '{}': unit not found", entry.name);
            }
            continue;
        }
        auto res = apply_service_action(entry, mountpoint);
        if (res) {
            const auto& status_str = (entry.action == gucc::profile::ServiceAction::Disable)
                ? "disabled"sv
                : "enabled"sv;
            spdlog::info("{} service '{}'", status_str, entry.name);
        } else if (entry.is_urgent) {
            spdlog::error("failed to configure required service '{}': {}", entry.name, res.error().context);
            return false;
        } else {
            spdlog::warn("failed to configure optional service '{}': {}", entry.name, res.error().context);
        }
    }
    return true;
}

auto make_net_profs_info(const InstallContext& ctx) noexcept -> gucc::package::NetProfileInfo {
    return {
        .net_profs_url          = ctx.net_profiles_url,
        .net_profs_fallback_url = ctx.net_profiles_fallback_url,
        .net_profs_user_path    = ctx.net_profiles_user_path,
    };
}

auto make_initcpio_config(const InstallContext& ctx, std::string_view root_filesystem, bool has_plymouth) noexcept
    -> gucc::initcpio::InitcpioConfig {
    return {
        .filesystem_type  = gucc::fs::string_to_filesystem_type(root_filesystem),
        .is_lvm           = ctx.crypto.is_lvm,
        .is_luks          = ctx.crypto.is_luks,
        .has_plymouth     = has_plymouth,
        .use_systemd_hook = true,
        .is_zfs_encrypted = ctx.zfs_encrypted,
    };
}

void drop_excluded(std::vector<std::string>& packages, const InstallContext& ctx) noexcept {
    std::erase_if(packages, [&ctx](const std::string& pkg) { return std::ranges::contains(ctx.excluded_packages, pkg); });
}

// Calamares getTargetPlatform: the live ISO's /etc/edition-tag
auto target_platform(const InstallContext& ctx) noexcept -> std::string {
    if (ctx.server_mode) {
        return "server";
    }
    static constexpr auto kEditionTag = "/etc/edition-tag"sv;
    if (std::error_code ec{}; !std::filesystem::exists(kEditionTag, ec)) {
        return "desktop";
    }
    const auto tag      = gucc::file_utils::read_whole_file(kEditionTag);
    const auto platform = gucc::utils::trim(tag.substr(0, tag.find('\n')));
    return platform.empty() ? std::string{"desktop"} : std::string{platform};
}

auto resolve_for(const InstallContext& ctx, std::string_view locale) noexcept
    -> std::expected<cachyos::installer::ResolvedPackages, std::string> {
    auto groups = gucc::package::get_netinstall_groups(make_net_profs_info(ctx));
    if (!groups) {
        return std::unexpected("failed to load netinstall groups");
    }
    const auto selection = cachyos::installer::package_selection(ctx, locale);
    if (!selection.desktop.empty() && !std::ranges::contains(*groups, selection.desktop, &gucc::profile::NetinstallGroup::desktop)) {
        return std::unexpected(fmt::format(FMT_COMPILE("no netinstall group for desktop '{}'"), selection.desktop));
    }
    auto resolved = cachyos::installer::resolve_package_set(*groups, selection);
    for (const auto& name : resolved.unknown_groups) {
        spdlog::warn("netinstall group '{}' not found. skipping", name);
    }
    return resolved;
}

}  // namespace

namespace cachyos::installer {

auto package_selection(const InstallContext& ctx, std::string_view locale) noexcept -> PackageSelection {
    return {
        .platform          = target_platform(ctx),
        .locale            = std::string{locale},
        .desktop           = ctx.server_mode ? std::string{} : ctx.desktop,
        .netinstall_groups = ctx.netinstall_groups,
        .excluded_packages = ctx.excluded_packages,
        .kernel            = ctx.kernel,
    };
}

auto install_base(const InstallContext& ctx) noexcept
    -> std::expected<void, std::string> {
    const auto& mountpoint = ctx.mountpoint;

    // Get the root filesystem type
    const auto& root_filesystem = gucc::fs::utils::get_mountpoint_fs(mountpoint);

    // the locale only matters for `$LOCALE` packages, never kernels
    const auto resolved = resolve_for(ctx, {});
    if (!resolved) {
        return std::unexpected(resolved.error());
    }
    auto pkg_list = gucc::package::get_pkglist_base(resolved->kernels, root_filesystem, ctx.server_mode, make_net_profs_info(ctx));
    if (!pkg_list.has_value()) {
        return std::unexpected("failed to get base package list");
    }
    drop_excluded(*pkg_list, ctx);
    const auto& base_pkgs = gucc::utils::join(*pkg_list, ' ');
    spdlog::info("Preparing for pkgs to install: '{}'", base_pkgs);

    spdlog::info("filesystem type on '{}' := '{}', LVM := {}, LUKS := {}", mountpoint, root_filesystem, ctx.crypto.is_lvm, ctx.crypto.is_luks);

    // Build GUCC install config
    const auto install_config = gucc::install::InstallConfig{
        .mountpoint      = mountpoint,
        .packages        = base_pkgs,
        .keymap          = ctx.keymap,
        .initcpio_config = make_initcpio_config(ctx, root_filesystem, false),
        .is_zfs          = !ctx.zfs_zpool_names.empty(),
        .hostcache       = ctx.hostcache,
    };

    // Run install_base
    if (!gucc::install::install_base(install_config)) {
        return std::unexpected("failed to install base");
    }

    // Marker file
    if (auto res = gucc::file_utils::write_file(gucc::utils::target_path(mountpoint, "/.base_installed"sv), {}); !res) {
        spdlog::warn("{}", res.error().context);
    }

    return {};
}

auto install_netinstall(std::vector<std::string> extra, std::string_view locale, const InstallContext& ctx) noexcept
    -> std::expected<void, std::string> {
    auto resolved = resolve_for(ctx, locale);
    if (!resolved) {
        return std::unexpected(std::move(resolved).error());
    }

    extra.append_range(resolved->critical);
    spdlog::info("Preparing for pkgs to install: '{}'", gucc::utils::join(extra, ' '));
    if (auto res = install_packages(extra, ctx.mountpoint, ctx.hostcache); !res) {
        return res;
    }

    // Calamares try_install: whatever the repos lack is skipped, a failing pass only warns
    auto optional = std::move(resolved->optional);
    if (const auto available = gucc::pacman::sync_packages(ctx.mountpoint)) {
        const auto missing = [&available](const std::string& pkg) { return !std::ranges::contains(*available, pkg); };
        if (const auto skipped = optional | std::ranges::views::filter(missing) | std::ranges::to<std::vector<std::string>>(); !skipped.empty()) {
            spdlog::warn("skipping optional packages missing from the repos: '{}'", fmt::join(skipped, " "));
        }
        std::erase_if(optional, missing);
    } else {
        spdlog::warn("could not list the sync databases, trying every optional package");
    }
    if (auto res = install_packages(optional, ctx.mountpoint, ctx.hostcache); !res) {
        spdlog::warn("optional packages: {}", res.error());
    }
    return {};
}

auto configure_desktop_extras(const InstallContext& ctx) noexcept
    -> std::expected<void, std::string> {
    const auto& mountpoint = ctx.mountpoint;

    if (gucc::plymouth::is_installed(mountpoint)) {
        spdlog::info("Plymouth detected in target, configuring boot splash");

        if (auto res = gucc::plymouth::set_default_theme("cachyos-bootanimation"sv, mountpoint); !res) {
            spdlog::error("Failed to set plymouth theme: {}", res.error().context);
        }

        // the Initramfs step builds the images
        const auto initcpio_config = make_initcpio_config(ctx, gucc::fs::utils::get_mountpoint_fs(mountpoint), true);
        const auto initcpio_path   = gucc::utils::target_path(mountpoint, "/etc/mkinitcpio.conf"sv);
        if (auto res = gucc::initcpio::setup_initcpio_config(initcpio_path, initcpio_config); !res) {
            return std::unexpected(fmt::format(FMT_COMPILE("failed to add the plymouth hook: {}"), gucc::to_string(res.error())));
        }
    }

    return {};
}

auto install_packages(const std::vector<std::string>& packages,
    std::string_view mountpoint, bool hostcache) noexcept
    -> std::expected<void, std::string> {
    /* clang-format off */
    if (packages.empty()) { return {}; }
    /* clang-format on */

    const auto& pkgs_str     = gucc::utils::join(packages, ' ');
    const auto target_config = gucc::utils::target_path(mountpoint, "/etc/pacman.conf"sv);
    if (!gucc::utils::run_pacstrap(mountpoint, pkgs_str, target_config, hostcache)) {
        return std::unexpected(fmt::format("failed to install packages: {}", pkgs_str));
    }
    return {};
}

auto remove_packages(const std::vector<std::string>& packages,
    std::string_view mountpoint) noexcept
    -> std::expected<void, std::string> {
    return lift(gucc::pacman::remove(packages, mountpoint), "failed to remove packages"sv);
}

auto enable_services(const InstallContext& ctx) noexcept
    -> std::expected<void, std::string> {
    spdlog::info("Enabling services...");
    const auto net_profs_info = make_net_profs_info(ctx);
    const auto& base_services = gucc::package::get_servicelist_base(ctx.server_mode, net_profs_info);
    if (!base_services) {
        return std::unexpected("failed to get base service list");
    }

    const auto& mountpoint = ctx.mountpoint;
    apply_services(*base_services, mountpoint);
    if (!ctx.server_mode) {
        const auto& desktop_services = gucc::package::get_servicelist_desktop(net_profs_info);
        if (!desktop_services) {
            return std::unexpected("failed to get desktop service list");
        }
        apply_services(*desktop_services, mountpoint);
    } else if (ctx.resolved_server) {
        // enable server profile services
        apply_services(ctx.resolved_server->services, mountpoint);
    }

    // Display manager detection (desktop mode only)
    if (!ctx.server_mode) {
        const auto detected = gucc::display_manager::detect_installed(mountpoint);
        if (!detected) {
            spdlog::debug("No display manager units found on target yet. Skipping DM enablement..");
        } else if (auto res = gucc::display_manager::enable(*detected, mountpoint); !res) {
            spdlog::error("Failed to enable display manager '{}': {}", gucc::display_manager::to_string(*detected), res.error().context);
        }
        if (detected == gucc::display_manager::Kind::Lightdm) {
            if (auto res = gucc::display_manager::configure_lightdm_greeter(mountpoint); !res) {
                spdlog::error("Failed to configure lightdm greeter: {}", res.error().context);
            }
        }
    }

    // Enable the ufw firewall when installed
    if (gucc::services::systemd_unit_exists("ufw", mountpoint)) {
        const bool has_kdeconnect = std::filesystem::exists(gucc::utils::target_path(mountpoint, "/usr/bin/kdeconnect-cli"sv));
        if (auto res = gucc::firewall::enable_ufw(mountpoint, has_kdeconnect); !res) {
            spdlog::warn("Failed to enable ufw firewall: {}", res.error().context);
        }
    }

    return {};
}

// TODO(vnepogodin): should be moved to own file at all
auto fetch_server_profiles(const InstallContext& ctx) noexcept
    -> std::expected<gucc::profile::ServerProfiles, std::string> {
    const auto content = gucc::fetch::fetch_file_from_url(ctx.server_profiles_url, ctx.server_profiles_fallback_url);
    if (!content) {
        return std::unexpected(fmt::format(FMT_COMPILE("could not fetch server profiles from '{}' (fallback '{}')"),
            ctx.server_profiles_url, ctx.server_profiles_fallback_url));
    }

    // toml tables come back sorted by id; unlisted profiles go last
    return lift(gucc::profile::parse_server_profiles(*content), "invalid server profiles doc")
        .transform([](gucc::profile::ServerProfiles&& profiles) {
            const auto& order = profiles.profile_order;
            std::ranges::stable_sort(profiles.profiles, {}, [&order](const gucc::profile::ServerProfile& profile) {
                return std::ranges::distance(order.begin(), std::ranges::find(order, profile.id));
            });
            return std::move(profiles);
        });
}

auto init_server_profile(InstallContext& ctx) noexcept
    -> std::expected<void, std::string> {
    if (ctx.server_profile.empty()) {
        return {};
    }

    auto profiles = fetch_server_profiles(ctx);
    if (!profiles) {
        return std::unexpected(std::move(profiles).error());
    }

    const gucc::profile::ServerUserExtras extras{
        .packages            = ctx.server_extra_packages,
        .firewall_tcp_ports  = ctx.server_extra_tcp_ports,
        .firewall_udp_ports  = ctx.server_extra_udp_ports,
        .ssh_authorized_keys = ctx.ssh_authorized_keys,
    };

    return lift(gucc::profile::resolve_server_profile(*profiles, ctx.server_profile, extras),
        fmt::format(FMT_COMPILE("cannot resolve server profile '{}'"), ctx.server_profile))
        .transform([&ctx](gucc::profile::ResolvedServerProfile&& resolved) { ctx.resolved_server = std::move(resolved); });
}

}  // namespace cachyos::installer
