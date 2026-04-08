#ifndef LOCALE_HPP
#define LOCALE_HPP

#include "gucc/export.hpp"

#include "gucc/error.hpp"

#include <string>       // for string
#include <string_view>  // for string_view
#include <vector>       // for vector

GUCC_EXPORT_BEGIN

namespace gucc::locale {

/// Set system language; @p formats_locale drives the LC_* format categories
/// (Calamares' "numbers and dates"), empty means @p locale.
auto set_locale(std::string_view locale, std::string_view mountpoint, std::string_view formats_locale = {}) noexcept -> Result<void>;

/// Writes locale.conf and enables both locales in locale.gen without running locale-gen.
auto prepare_locale_set(std::string_view locale, std::string_view mountpoint, std::string_view formats_locale = {}) noexcept -> Result<void>;

// List possible locales
auto get_possible_locales() noexcept -> std::vector<std::string>;

// Set X11 keyboard layout
auto set_xkbmap(std::string_view xkbmap, std::string_view mountpoint) noexcept -> Result<void>;

// Get available X11 keymap layouts from localectl
auto get_x11_keymap_layouts() noexcept -> std::vector<std::string>;

/// @brief Parse locale.gen content and extract UTF-8 locales
/// @param content Raw content of /etc/locale.gen
/// @return vector of locale names
auto parse_locale_gen(std::string_view content) noexcept -> std::vector<std::string>;

// Set console keymap
auto set_keymap(std::string_view keymap, std::string_view mountpoint) noexcept -> Result<void>;

// Get available console keymaps from localectl
auto get_vconsole_keymap_list() noexcept -> std::vector<std::string>;

}  // namespace gucc::locale

namespace gucc::locale::detail {

[[nodiscard]] auto uncomment_locale(std::string_view content, std::string_view locale) noexcept -> std::string;

}  // namespace gucc::locale::detail

GUCC_EXPORT_END

#endif  // LOCALE_HPP
