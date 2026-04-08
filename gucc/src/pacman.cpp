#include "gucc/pacman.hpp"
#include "gucc/io_utils.hpp"
#include "gucc/string_utils.hpp"

#include <array>    // for array
#include <ranges>   // for ranges::to
#include <string>   // for string
#include <utility>  // for move
#include <vector>   // for vector

#include <fmt/compile.h>
#include <fmt/format.h>

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

auto pacman_argv(std::span<const std::string_view> flags, std::span<const std::string> pkgs) noexcept -> std::vector<std::string> {
    std::vector<std::string> argv{"/usr/bin/pacman"};
    argv.insert(argv.end(), flags.begin(), flags.end());
    argv.append_range(pkgs);
    return argv;
}

}  // namespace

namespace gucc::pacman {

auto is_installed(std::string_view pkg, std::optional<std::string_view> root) noexcept -> bool {
    const std::vector<std::string> argv{"/usr/bin/pacman"s, "-Qq"s, std::string{pkg}};
    return root ? utils::arch_chroot_query_checked(argv, *root) : utils::query_checked(argv);
}

auto install(std::span<const std::string> pkgs) noexcept -> Result<void> {
    if (pkgs.empty()) {
        return {};
    }
    // shouldn't be used anyways.. use pacstrap for installing
    static constexpr std::array kFlags{"-Sy"sv, "--noconfirm"sv};
    return utils::exec_or_error(pacman_argv(kFlags, pkgs), "install packages"sv);
}

auto ensure_installed(std::string_view pkg) noexcept -> Result<void> {
    if (is_installed(pkg)) {
        return {};
    }
    const std::array pkgs{std::string{pkg}};
    return install(pkgs);
}

auto sync_packages(std::string_view root) noexcept -> std::optional<std::vector<std::string>> {
    // dry runs print nothing, an empty list would skip every package
    return utils::arch_chroot_output("/usr/bin/pacman -Slq"sv, root)
        .transform([](const std::string& output) {
            return utils::make_split_view(output) | std::ranges::to<std::vector<std::string>>();
        })
        .and_then([](std::vector<std::string>&& names) {
            return names.empty() ? std::nullopt : std::make_optional(std::move(names));
        });
}

auto remove(std::span<const std::string> pkgs, std::string_view root) noexcept -> Result<void> {
    if (pkgs.empty()) {
        return {};
    }
    static constexpr std::array kFlags{"-Rsn"sv, "--noconfirm"sv};
    return utils::arch_chroot_or_error(pacman_argv(kFlags, pkgs), root, "remove packages"sv);
}

}  // namespace gucc::pacman
