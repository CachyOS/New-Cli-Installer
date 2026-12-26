#include "cachyos/steps.hpp"

// import gucc
#include "gucc/block_devices.hpp"
#include "gucc/luks_swap.hpp"
#include "gucc/string_utils.hpp"

#include <optional>     // for optional
#include <string>       // for string
#include <string_view>  // for string_view

#include <fmt/compile.h>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

using namespace std::string_view_literals;

namespace {

// The crypttab entry formats this device on every boot, so it must never name another partition.
// Kernel names like /dev/sda2 can change between boots.
auto persistent_swap_source(std::string_view swap_device) noexcept -> std::optional<std::string> {
    const auto device = gucc::disk::query_block_device(swap_device);
    if (!device) {
        return std::nullopt;
    }
    if (device->partuuid && !device->partuuid->empty()) {
        return fmt::format(FMT_COMPILE("PARTUUID={}"), gucc::utils::to_lower(*device->partuuid));
    }
    // device-mapper names, e.g. of logical volumes, stay the same
    return swap_device.starts_with("/dev/mapper/"sv) ? std::optional{std::string{swap_device}} : std::nullopt;
}

}  // namespace

namespace cachyos::installer::steps {

auto encrypt_swap(const InstallContext& ctx) noexcept -> std::vector<std::string> {
    std::vector<std::string> warnings;
    if (!ctx.encrypt_swap || ctx.swap_device.empty()) {
        return warnings;
    }
    auto source_device = persistent_swap_source(ctx.swap_device);
    if (!source_device) {
        spdlog::warn("luks_swap: no persistent name for {}, not encrypting it", ctx.swap_device);
        warnings.emplace_back("swap is not encrypted: no persistent name for the device");
        return warnings;
    }
    const gucc::luks_swap::RandomKeyConfig swap_cfg{
        .source_device = *std::move(source_device),
    };
    if (!gucc::luks_swap::add_crypttab_entry(swap_cfg, ctx.mountpoint)) {
        spdlog::warn("luks_swap: failed to add crypttab entry for {}", ctx.swap_device);
        warnings.emplace_back("luks_swap crypttab entry failed");
    }
    if (!gucc::luks_swap::replace_swap_in_fstab(swap_cfg.mapper_name, ctx.mountpoint)) {
        spdlog::warn("luks_swap: failed to rewrite fstab swap entry for /dev/mapper/{}",
            swap_cfg.mapper_name);
        warnings.emplace_back("luks_swap fstab rewrite failed");
    }
    return warnings;
}

}  // namespace cachyos::installer::steps
