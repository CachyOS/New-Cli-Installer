#ifndef SIMPLE_TUI_HPP
#define SIMPLE_TUI_HPP

#include "cachyos/installer_config.hpp"

namespace tui {

/// The headless install; the simple wizard ends in it too.
[[nodiscard]] auto run_install(const cachyos::installer::InstallerConfig& config) noexcept -> bool;

/// Wizard answers on top of the startup config, as the headless path takes them.
[[nodiscard]] auto simple_install_config(cachyos::installer::InstallerConfig config) noexcept -> cachyos::installer::InstallerConfig;

void menu_simple() noexcept;

}  // namespace tui

#endif  // SIMPLE_TUI_HPP
