#include "doctest_compatibility.h"

#include "cachyos/validators.hpp"

#include <string_view>

using namespace std::string_view_literals;
using cachyos::installer::validate_password;

TEST_CASE("password validation")
{
    SECTION("calamares minimum of 4 characters")
    {
        CHECK(validate_password("abcd"sv));
        CHECK(validate_password("a longer passphrase"sv));
    }
    SECTION("too short")
    {
        CHECK_FALSE(validate_password(""sv));
        const auto res = validate_password("abc"sv);
        REQUIRE_FALSE(res);
        CHECK_EQ(res.error(), "password is shorter than 4 characters"sv);
    }
}
