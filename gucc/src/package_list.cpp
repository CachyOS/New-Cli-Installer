#include "gucc/package_list.hpp"
#include "gucc/cpu.hpp"
#include "gucc/fetch_file.hpp"
#include "gucc/fs_utils.hpp"
#include "gucc/package_profiles.hpp"

#include <algorithm>    // for find, for_each
#include <ranges>       // for ranges::*
#include <span>         // for span
#include <string>       // for string
#include <type_traits>  // for invoke_result_t
#include <utility>      // for forward
#include <vector>       // for erase_if

#include <fmt/compile.h>
#include <fmt/format.h>

#include <spdlog/spdlog.h>

using namespace std::string_view_literals;

namespace {

constinit std::optional<std::string> cached_content;  // NOLINT
constinit std::string cached_url;                     // NOLINT
constinit std::string cached_fallback_url;            // NOLINT
constinit std::string cached_user_path;               // NOLINT

// layers, lowest first: vendored (fallback url) < fetched (url) < user. so groups missing from an
// older fetched doc still come from the vendored one
auto fetch_net_profiles_cached(const gucc::package::NetProfileInfo& info) noexcept -> std::optional<std::string> {
    if (cached_content
        && cached_url == info.net_profs_url
        && cached_fallback_url == info.net_profs_fallback_url
        && cached_user_path == info.net_profs_user_path) {
        spdlog::debug("net profiles: using cached content");
        return cached_content;
    }

    std::vector<std::string> contents;
    const auto add_layer = [&contents](std::string_view url, std::string_view what) {
        if (url.empty()) {
            return;
        }
        if (auto content = gucc::fetch::fetch_file(url)) {
            // merging an older doc would mix its desktop lists with the groups, so it is rejected whole
            if (const auto schema = gucc::profile::net_profiles_schema(*content); schema < gucc::profile::kNetProfilesSchema) {
                spdlog::warn("net profiles: ignoring {} layer '{}': schema {} < {}", what, url, schema, gucc::profile::kNetProfilesSchema);
                return;
            }
            contents.emplace_back(std::move(*content));
        } else {
            spdlog::warn("net profiles: could not load {} layer from '{}', ignoring it", what, url);
        }
    };
    add_layer(info.net_profs_fallback_url, "vendored"sv);
    if (info.net_profs_url != info.net_profs_fallback_url) {
        add_layer(info.net_profs_url, "fetched"sv);
    }
    if (contents.empty()) {
        spdlog::error("net profiles: failed to load base layer (url '{}', fallback '{}')", info.net_profs_url, info.net_profs_fallback_url);
        return std::nullopt;
    }
    add_layer(info.net_profs_user_path, "user"sv);

    const std::vector<std::string_view> layers(contents.begin(), contents.end());
    auto merged = gucc::profile::load_layered_net_profiles(layers);
    if (!merged) {
        spdlog::error("net profiles: failed to merge layered net profiles");
        return std::nullopt;
    }

    cached_url          = info.net_profs_url;
    cached_fallback_url = info.net_profs_fallback_url;
    cached_user_path    = info.net_profs_user_path;
    cached_content      = std::move(merged);
    return cached_content;
}

auto load_net_profs_content(const gucc::package::NetProfileInfo& info) noexcept -> std::optional<std::string> {
    // must have at least single valid net profile url
    if (info.net_profs_url.empty() && info.net_profs_fallback_url.empty()) {
        spdlog::error("Invalid netprofiles info: cannot be empty");
        return std::nullopt;
    }
    auto content = fetch_net_profiles_cached(info);
    if (!content) {
        spdlog::error("Failed to get net profiles content");
        return std::nullopt;
    }
    return content;
}

template <typename Parser>
auto load_net_profiles_as(const gucc::package::NetProfileInfo& info, Parser&& parse) noexcept -> std::invoke_result_t<Parser, std::string_view> {
    auto content = load_net_profs_content(info);
    if (!content) {
        return std::nullopt;
    }
    auto parsed = std::forward<Parser>(parse)(*content);
    if (!parsed) {
        spdlog::error("Failed to parse net profiles");
    }
    return parsed;
}

}  // namespace

namespace gucc::package {

auto get_pkglist_base(std::span<const std::string> kernel_packages, std::string_view root_filesystem, bool server_mode, NetProfileInfo net_profile_info) noexcept -> std::optional<std::vector<std::string>> {
    const auto& is_root_on_zfs      = (root_filesystem == "zfs"sv);
    const auto& is_root_on_btrfs    = (root_filesystem == "btrfs"sv);
    const auto& is_root_on_bcachefs = (root_filesystem == "bcachefs"sv);

    std::vector<std::string> pkg_list(kernel_packages.begin(), kernel_packages.end());
    if (is_root_on_zfs) {
        const auto is_zfs_kernel = [](const std::string& pkg) { return pkg.starts_with("linux-cachyos") && !pkg.ends_with("-headers"); };
        pkg_list.append_range(kernel_packages
            | std::ranges::views::filter(is_zfs_kernel)
            | std::ranges::views::transform([](const std::string& pkg) { return fmt::format(FMT_COMPILE("{}-zfs"), pkg); })
            | std::ranges::to<std::vector<std::string>>());
        pkg_list.emplace_back("zfs-utils");
    }
    if (is_root_on_bcachefs) {
        pkg_list.emplace_back("bcachefs-tools");
    }

    auto base_net_profs = load_net_profiles_as(net_profile_info, profile::parse_base_profiles);
    if (!base_net_profs) {
        return std::nullopt;
    }

    if (!server_mode && is_root_on_btrfs) {
        pkg_list.insert(pkg_list.cend(), {"snapper", "btrfs-assistant-git"});
    }
    pkg_list.append_range(base_net_profs->base_packages);

    // Dynamically add CPU-specific microcode package
    const auto cpu_vendor = cpu::get_cpu_vendor();
    if (cpu_vendor == cpu::CpuVendor::Intel) {
        pkg_list.emplace_back("intel-ucode");
    } else if (cpu_vendor == cpu::CpuVendor::AMD) {
        pkg_list.emplace_back("amd-ucode");
    }

    return std::make_optional<std::vector<std::string>>(pkg_list);
}

auto get_pkglist_desktop(std::string_view desktop_env, NetProfileInfo net_profile_info) noexcept -> std::optional<std::vector<std::string>> {
    auto groups = load_net_profiles_as(net_profile_info, profile::parse_netinstall_groups);
    if (!groups) {
        return std::nullopt;
    }
    const auto group = std::ranges::find(*groups, desktop_env, &profile::NetinstallGroup::desktop);
    if (group == groups->end()) {
        spdlog::warn("net profiles: no netinstall group for desktop '{}'", desktop_env);
        return std::make_optional<std::vector<std::string>>();
    }
    std::vector<std::string> pkg_list{};
    const auto collect = [&pkg_list](this const auto& self, const profile::NetinstallGroup& node) -> void {
        pkg_list.append_range(node.packages);
        std::ranges::for_each(node.subgroups, self);
    };
    collect(*group);
    return std::make_optional(std::move(pkg_list));
}

auto get_netinstall_groups(NetProfileInfo net_profile_info) noexcept -> std::optional<std::vector<profile::NetinstallGroup>> {
    return load_net_profiles_as(net_profile_info, profile::parse_netinstall_groups);
}

auto get_servicelist_base(bool server_mode, NetProfileInfo net_profile_info) noexcept -> std::optional<std::vector<profile::ServiceEntry>> {
    auto base_profs = load_net_profiles_as(net_profile_info, profile::parse_base_profiles);
    if (!base_profs) {
        return std::nullopt;
    }

    // Skip sshd for desktop mode
    auto services = std::move(base_profs->base_services);
    if (!server_mode) {
        std::erase_if(services, [](const profile::ServiceEntry& entry) {
            return entry.name == "sshd";
        });
    }
    return std::make_optional(std::move(services));
}

auto get_servicelist_desktop(NetProfileInfo net_profile_info) noexcept -> std::optional<std::vector<profile::ServiceEntry>> {
    return load_net_profiles_as(net_profile_info, profile::parse_base_profiles).transform([](profile::BaseProfiles base_profs) {
        return std::move(base_profs.base_desktop_services);
    });
}

}  // namespace gucc::package
