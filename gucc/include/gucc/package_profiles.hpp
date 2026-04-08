#pragma once

#include "gucc/export.hpp"

#include <cstdint>      // for int64_t, uint8_t
#include <optional>     // for optional
#include <string>       // for string
#include <string_view>  // for string_view
#include <utility>      // for pair
#include <vector>       // for vector

GUCC_EXPORT_BEGIN

namespace gucc::profile {

enum class ServiceAction : std::uint8_t {
    Enable,
    Disable,
};

struct ServiceEntry {
    bool is_user_service{false};
    bool is_urgent{false};
    ServiceAction action{ServiceAction::Enable};
    std::string name;
};

struct BaseProfiles {
    /// The pacstrap set: Calamares pacstrap.conf `basePackages`.
    std::vector<std::string> base_packages{};
    std::vector<ServiceEntry> base_services{};
    std::vector<ServiceEntry> base_desktop_services{};
};

/// A Calamares netinstall.yaml group; subgroups nest via `[[...subgroup]]`.
/// `selected` and `critical` are already resolved against the parent at parse time.
struct NetinstallGroup {
    std::string name{};
    /// English; translations from `description[<lang>]` keys go to `descriptions`.
    std::string description{};
    std::vector<std::pair<std::string, std::string>> descriptions{};
    // symbol name for the GUI
    std::string icon{};
    /// Target platform (`desktop`, `handheld`, ...); `any` matches every platform.
    std::string platform{"any"};
    /// Desktop id (`kde`, `gnome`, ...) whose choice turns this group on.
    std::string desktop{};
    bool selected{false};
    /// Never shown; installed when selected and its nearest visible ancestor is.
    bool hidden{false};
    /// A failing install aborts; non-critical packages are installed best-effort.
    bool critical{false};
    /// Shown checked-state is read-only.
    bool immutable{false};
    /// No checkbox, children are still selectable.
    bool noncheckable{false};
    /// Start expanded in the tree view.
    bool expanded{false};
    bool is_bundle{false};
    /// The kernel set, replaced by an explicit kernel choice.
    bool kernels{false};
    std::vector<std::string> packages{};
    std::vector<NetinstallGroup> subgroups{};
};

// Parse base profiles
auto parse_base_profiles(std::string_view config_content) noexcept -> std::optional<BaseProfiles>;

// Parse netinstall groups.
auto parse_netinstall_groups(std::string_view config_content) noexcept -> std::optional<std::vector<NetinstallGroup>>;

/// Layers below this `schema` predate the netinstall mirror and list desktops twice.
inline constexpr std::int64_t kNetProfilesSchema = 2;

/// The doc's top-level `schema`; 0 when absent or unparsable.
auto net_profiles_schema(std::string_view config_content) noexcept -> std::int64_t;

/// Recursively merge two net-profiles TOML documents.
auto merge_net_profiles(std::string_view lower, std::string_view higher) noexcept -> std::optional<std::string>;

/// Fold an ordered list of net-profiles TOML sources into a single doc.
auto load_layered_net_profiles(const std::vector<std::string_view>& layers) noexcept -> std::optional<std::string>;

}  // namespace gucc::profile

GUCC_EXPORT_END
