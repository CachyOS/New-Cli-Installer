#include "doctest_compatibility.h"

#include "gucc/logger.hpp"
#include "gucc/testing/command_stub.hpp"
#include "gucc/user.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

#include <spdlog/sinks/callback_sink.h>
#include <spdlog/spdlog.h>

using gucc::utils::testing::RecordedCall;
using gucc::utils::testing::ScopedCommandStub;

using namespace std::string_literals;
using namespace std::string_view_literals;

namespace {

void install_noop_logger() {
    auto callback_sink = std::make_shared<spdlog::sinks::callback_sink_mt>([](const spdlog::details::log_msg&) { });
    auto logger        = std::make_shared<spdlog::logger>("default", callback_sink);
    spdlog::set_default_logger(logger);
    gucc::logger::set_logger(logger);
}

auto useradd_argv(const gucc::user::UserInfo& info) -> std::vector<std::string> {
    ScopedCommandStub stub;
    stub.on_prefix("openssl passwd", {.output = "$6$hash\n"});
    stub.on([](const gucc::utils::InterceptedCommand&) { return true; }, {});

    REQUIRE(gucc::user::create_new_user(info, {"users"s}, "/mnt"sv));

    const auto calls = stub.calls();
    const auto call  = std::ranges::find_if(calls, [](const RecordedCall& rec) { return !rec.argv.empty() && rec.argv.front() == "/usr/bin/useradd"sv; });
    REQUIRE(call != calls.end());
    return call->argv;
}

}  // namespace

TEST_CASE("create_new_user passes the full name as GECOS")
{
    install_noop_logger();

    SECTION("full name set")
    {
        const auto argv = useradd_argv({.username = "jane", .full_name = "Jane Doe", .password = "pass", .shell = "/bin/bash"});
        CHECK_EQ(argv, std::vector{"/usr/bin/useradd"s, "-m"s, "-U"s, "-s"s, "/bin/bash"s, "-c"s, "Jane Doe"s, "jane"s});
    }
    SECTION("full name empty")
    {
        const auto argv = useradd_argv({.username = "jane", .password = "pass"});
        CHECK_EQ(argv, std::vector{"/usr/bin/useradd"s, "-m"s, "-U"s, "jane"s});
    }
}
