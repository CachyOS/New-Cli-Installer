#include "cachyos/packages.hpp"
#include "cachyos/steps.hpp"

namespace cachyos::installer::steps {

auto has_desktop(const InstallContext& ctx) noexcept -> bool {
    return !ctx.server_mode && !ctx.desktop.empty();
}

auto desktop(const SystemSettings& sys, const InstallContext& ctx) noexcept -> std::expected<void, std::string> {
    // the default groups are the desktop system even with no desktop picked, as in Calamares
    if (ctx.server_mode) {
        return {};
    }
    return install_netinstall({}, sys.locale, ctx);
}

}  // namespace cachyos::installer::steps
