#include "gucc/keyboard.hpp"
#include "gucc/file_utils.hpp"
#include "gucc/io_utils.hpp"
#include "gucc/string_utils.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <fmt/compile.h>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

auto as_view(const std::optional<std::string>& opt) noexcept -> std::optional<std::string_view> {
    return opt.transform([](const std::string& str) { return std::string_view{str}; });
}

auto write_config(std::string_view dir, std::string_view filename, std::string_view body) noexcept -> gucc::Result<void> {
    if (auto res = gucc::file_utils::create_directories(dir); !res) {
        return res;
    }
    const auto path = gucc::utils::target_path(dir, filename);
    if (auto res = gucc::file_utils::write_file(path, body); !res) {
        return res;
    }
    spdlog::info("keyboard: {} written", path);
    return {};
}

enum class XkbSection : std::uint8_t {
    None,
    Model,
    Layout,
    Variant,
};

auto xkb_section(std::string_view header) noexcept -> XkbSection {
    if (header == "model"sv) {
        return XkbSection::Model;
    }
    if (header == "layout"sv) {
        return XkbSection::Layout;
    }
    if (header == "variant"sv) {
        return XkbSection::Variant;
    }
    return XkbSection::None;
}

}  // namespace

namespace gucc::keyboard {

auto parse_xkb_rules(std::string_view content) noexcept -> XkbRules {
    XkbRules rules{};
    auto section = XkbSection::None;
    for (const auto line : utils::nonblank_lines(content)) {
        if (line.starts_with('!')) {
            section = xkb_section(utils::trim(line.substr(1)));
            continue;
        }
        // `  name   description`; variant descriptions are `layout: text`
        const auto name        = utils::first_field(line);
        const auto description = utils::trim(line.substr(name.size()));
        switch (section) {
        case XkbSection::Model:
            rules.models.emplace_back(std::string{name}, std::string{description});
            break;
        case XkbSection::Layout:
            rules.layouts.emplace_back(std::string{name}, std::string{description});
            break;
        case XkbSection::Variant:
            if (const auto parts = utils::split_once(description, ':')) {
                rules.variants.emplace_back(std::string{parts->first}, std::string{name}, std::string{utils::trim(parts->second)});
            }
            break;
        case XkbSection::None:
            break;
        }
    }
    return rules;
}

auto get_xkb_rules() noexcept -> XkbRules {
    return parse_xkb_rules(file_utils::read_whole_file("/usr/share/X11/xkb/rules/base.lst"sv));
}

auto make_vconsole_conf(std::string_view keymap, std::optional<std::string_view> font) noexcept -> std::string {
    auto out = fmt::format(FMT_COMPILE("KEYMAP={}\n"), keymap);
    if (font) {
        out += fmt::format(FMT_COMPILE("FONT={}\n"), *font);
    }
    return out;
}

auto make_x11_keymap_conf(std::string_view layout,
    std::optional<std::string_view> model,
    std::optional<std::string_view> variant,
    std::optional<std::string_view> options) noexcept -> std::string {
    std::string body;
    body.reserve(256);
    body += "Section \"InputClass\"\n"sv;
    body += "    Identifier \"system-keyboard\"\n"sv;
    body += "    MatchIsKeyboard \"on\"\n"sv;
    body += fmt::format(FMT_COMPILE("    Option \"XkbLayout\" \"{}\"\n"), layout);
    if (model) {
        body += fmt::format(FMT_COMPILE("    Option \"XkbModel\" \"{}\"\n"), *model);
    }
    if (variant) {
        body += fmt::format(FMT_COMPILE("    Option \"XkbVariant\" \"{}\"\n"), *variant);
    }
    if (options) {
        body += fmt::format(FMT_COMPILE("    Option \"XkbOptions\" \"{}\"\n"), *options);
    }
    body += "EndSection\n"sv;
    return body;
}

auto apply(const Config& cfg, std::string_view root_mountpoint) noexcept -> Result<void> {
    if (cfg.console_keymap) {
        if (auto res = write_config(utils::target_path(root_mountpoint, "/etc"sv), "vconsole.conf"sv, make_vconsole_conf(*cfg.console_keymap, as_view(cfg.console_font))); !res) {
            return res;
        }
    }

    if (cfg.x11_layout) {
        const auto body = make_x11_keymap_conf(*cfg.x11_layout,
            as_view(cfg.x11_model), as_view(cfg.x11_variant), as_view(cfg.x11_options));
        if (auto res = write_config(utils::target_path(root_mountpoint, "/etc/X11/xorg.conf.d"sv), "00-keyboard.conf"sv, body); !res) {
            return res;
        }
    }

    return {};
}

auto set_host_keymap(std::string_view keymap) noexcept -> Result<void> {
    return utils::exec_or_error(std::vector{"/usr/bin/localectl"s, "set-keymap"s, std::string{keymap}}, "set host keymap"sv);
}

}  // namespace gucc::keyboard
