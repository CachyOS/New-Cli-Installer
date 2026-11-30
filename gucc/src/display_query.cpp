#include "gucc/display_query.hpp"
#include "gucc/io_utils.hpp"

#include "detail/lsblk_json.hpp"

#include <rapidjson/document.h>

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

using gucc::display::detail::parse_panel_orientation;

constexpr auto get_rotation_val() noexcept {
    return gucc::utils::query_output({"/usr/bin/drm_info"s, "-j"s})
        .and_then(parse_panel_orientation);
}

}  // namespace

namespace gucc::display::detail {

auto parse_panel_orientation(std::string_view drm_info_json) noexcept -> std::optional<std::uint64_t> {
    namespace json = gucc::detail::lsblk_json;

    rapidjson::Document document;
    if (!json::parse(document, drm_info_json)) {
        return std::nullopt;
    }
    // top level is keyed by card node, only the first connector of each card is a panel candidate
    for (const auto& card : document.GetObject()) {
        const auto connectors = json::array(card.value, "connectors"sv);
        if (connectors.Empty()) {
            continue;
        }
        if (const auto* orientation = json::member(json::member(*connectors.Begin(), "properties"sv), "panel orientation"sv)) {
            return json::uint64(*orientation, "value"sv);
        }
    }
    return std::nullopt;
}

}  // namespace gucc::display::detail

namespace gucc::display {

auto get_panel_rotation() noexcept -> std::optional<Rotation> {
    const auto orientation = get_rotation_val();
    switch (orientation.value_or(0)) {
    case 1:
        return Rotation::Degrees180;
    case 2:
        return Rotation::Degrees270;
    case 3:
        return Rotation::Degrees90;
    default:
        return std::nullopt;
    }
}

}  // namespace gucc::display
