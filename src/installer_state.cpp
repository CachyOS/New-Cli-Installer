#include "installer_state.hpp"

#include <cstdint>  // for int32_t

#include <ranges>  // for ranges::*
#include <vector>  // for vector

namespace {

constexpr auto menu_mode(std::int32_t menus) noexcept -> tui::MenuMode {
    switch (menus) {
    case 1:
        return tui::MenuMode::Simple;
    case 2:
        return tui::MenuMode::Advanced;
    default:
        return tui::MenuMode::Ask;
    }
}

auto make_state(const cachyos::installer::InstallerConfig& config) noexcept -> tui::InstallerState {
    tui::InstallerState st{};
    st.inputs = cachyos::installer::installer_config_inputs(config);

    st.bootloader = config.bootloader.and_then(gucc::bootloader::bootloader_from_string);

    auto& disk                  = st.disk;
    disk.mount_opts             = config.mount_opts.value_or("");
    disk.use_default_subvolumes = config.use_default_subvolumes;

    // TODO(vnepogodin): shouldn't require manual conversion
    disk.btrfs_subvolumes = config.subvolumes
        | std::ranges::views::transform([](const auto& subvol) { return gucc::fs::BtrfsSubvolume{.subvolume = subvol.subvolume, .mountpoint = subvol.mountpoint}; })
        | std::ranges::to<std::vector<gucc::fs::BtrfsSubvolume>>();

    st.config = config;
    st.menus  = menu_mode(config.menus);
    return st;
}

}  // namespace

namespace tui {

void init_state(const cachyos::installer::InstallerConfig& config) noexcept {
    state() = make_state(config);
}

auto state() noexcept -> InstallerState& {
    static InstallerState state_c{};
    return state_c;
}

}  // namespace tui
