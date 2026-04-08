#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest_compatibility.h"

#include "simple_tui.hpp"

#include "cachyos/installer_config.hpp"
#include "cachyos/orchestrator.hpp"

// import gucc
#include "gucc/logger.hpp"
#include "gucc/testing/command_stub.hpp"

#include <algorithm>    // for ranges::contains
#include <memory>       // for make_shared
#include <string>       // for string
#include <string_view>  // for string_view
#include <utility>      // for move
#include <variant>      // for get_if
#include <vector>       // for vector

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace inst = cachyos::installer;

namespace {

void install_noop_logger() {
    auto sink   = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    auto logger = std::make_shared<spdlog::logger>("default", sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);
}

// startup presets plus what the wizard asks for
auto wizard_answers() -> inst::InstallerConfig {
    auto cfg              = inst::get_default_config();
    cfg.menus             = 1;
    cfg.post_install      = "/root/post.sh";
    cfg.user_groups       = {"wheel", "video"};
    cfg.autologin         = true;
    cfg.encrypt_swap      = true;
    cfg.carry_network     = false;
    cfg.netinstall_groups = {"Gaming"};
    cfg.console_keymap    = "de-latin1";

    cfg.device     = "/dev/vda";
    cfg.fs_name    = "btrfs";
    cfg.bootloader = "grub";
    cfg.hostname   = "cachyos";
    cfg.locale     = "de_DE.UTF-8";
    cfg.xkbmap     = "de";
    cfg.timezone   = "Europe/Berlin";
    cfg.root_pass  = "rootpw";
    cfg.user_name  = "alice";
    cfg.user_pass  = "userpw";
    cfg.user_shell = "/bin/zsh";
    cfg.kernel     = "linux-cachyos";
    cfg.desktop    = "kde";
    return cfg;
}

constexpr auto kEquivalentJson = R"({
    "menus": 1,
    "headless_mode": true,
    "allow_auto_partition": true,
    "device": "/dev/vda",
    "fs_name": "btrfs",
    "bootloader": "grub",
    "hostname": "cachyos",
    "locale": "de_DE.UTF-8",
    "xkbmap": "de",
    "console_keymap": "de-latin1",
    "timezone": "Europe/Berlin",
    "root_pass": "rootpw",
    "user_name": "alice",
    "user_pass": "userpw",
    "user_shell": "/bin/zsh",
    "kernel": "linux-cachyos",
    "desktop": "kde",
    "post_install": "/root/post.sh",
    "user_groups": ["wheel", "video"],
    "autologin": true,
    "encrypt_swap": true,
    "carry_network": false,
    "netinstall_groups": ["Gaming"]
})"sv;

}  // namespace

TEST_CASE("simple_install_config")
{
    SECTION("keeps presets and opts into the headless path")
    {
        const auto cfg = tui::simple_install_config(wizard_answers());
        CHECK(cfg.headless_mode);
        CHECK(cfg.allow_auto_partition);
        CHECK_EQ(cfg.hw_clock, "utc"sv);
        CHECK_EQ(cfg.desktop, "kde"sv);
        CHECK_EQ(cfg.post_install, "/root/post.sh"sv);
        CHECK(cfg.user_groups == std::vector<std::string>{"wheel", "video"});
        CHECK(cfg.autologin);
        CHECK(cfg.encrypt_swap);
        CHECK_FALSE(cfg.carry_network);
        CHECK_EQ(cfg.console_keymap, "de-latin1"sv);
    }
    SECTION("preset hw_clock wins")
    {
        auto answers     = wizard_answers();
        answers.hw_clock = "localtime";
        CHECK_EQ(tui::simple_install_config(std::move(answers)).hw_clock, "localtime"sv);
    }
    SECTION("server profile drops the desktop")
    {
        auto answers                = wizard_answers();
        answers.server_mode         = true;
        answers.server_profile      = "minimal";
        answers.ssh_authorized_keys = {"ssh-ed25519 AAAA alice"};
        const auto cfg              = tui::simple_install_config(std::move(answers));
        CHECK_FALSE(cfg.desktop.has_value());
        CHECK(inst::validate_headless_config(cfg).has_value());
    }
    SECTION("passes headless validation")
    {
        const auto valid = inst::validate_headless_config(tui::simple_install_config(wizard_answers()));
        CHECK(valid.has_value());
    }
    SECTION("missing answers are all reported")
    {
        auto answers = wizard_answers();
        answers.user_pass.reset();
        answers.root_pass.reset();
        const auto valid = inst::validate_headless_config(tui::simple_install_config(std::move(answers)));
        REQUIRE_FALSE(valid.has_value());
        REQUIRE_EQ(valid.error().size(), 1);
        CHECK(valid.error().front().contains("'user_pass'"sv));
        // root_pass falls back to user_pass
        CHECK_FALSE(valid.error().front().contains("'root_pass'"sv));
    }
}

TEST_CASE("simple mode plans like the equivalent headless config")
{
    install_noop_logger();
    // detect_system probes modules and the efivarfs mount
    gucc::utils::testing::ScopedCommandStub stub;
    stub.on_prefix("/usr/bin/modprobe "s, {});
    stub.on_prefix("findmnt "s, {.output = "efivarfs"s});

    const auto parsed = inst::parse_installer_config(kEquivalentJson);
    REQUIRE(parsed.has_value());

    const auto from_wizard = inst::installer_config_to_inputs(tui::simple_install_config(wizard_answers()));
    const auto from_json   = inst::installer_config_to_inputs(*parsed);
    REQUIRE_MESSAGE(from_wizard.has_value(), from_wizard.error());
    REQUIRE_MESSAGE(from_json.has_value(), from_json.error());

    CHECK(inst::plan_steps(from_wizard->ctx) == inst::plan_steps(from_json->ctx));
    CHECK(std::ranges::contains(inst::plan_steps(from_wizard->ctx), inst::StepId::PostInstall));

    const auto* layout = std::get_if<inst::partition_strategy::CreateLayout>(&from_wizard->ctx.strategy);
    REQUIRE(layout != nullptr);
    CHECK_EQ(layout->device, "/dev/vda"sv);
    CHECK_EQ(from_wizard->ctx.keymap, from_json->ctx.keymap);
    CHECK(from_wizard->sys.hw_clock == from_json->sys.hw_clock);
}
