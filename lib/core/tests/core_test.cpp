#include "core/error.hpp"
#include "core/types.hpp"

#include <catch2/catch_test_macros.hpp>

namespace aw::smlq_sfw::core {

TEST_CASE("core: types compile", "[core]") {
    ChatId chat = 123;
    MessageId msg = 456;
    UserId user = 789;
    TraceId trace = "0123456789abcdef";

    REQUIRE(chat == 123);
    REQUIRE(msg == 456);
    REQUIRE(user == 789);
    REQUIRE(trace.length() == 16);
}

TEST_CASE("core: error codes have names", "[core]") {
    Error err(ErrorCode::channel_auth_fail, "auth failed", "0123456789abcdef");
    REQUIRE(err.code_name() == "channel_auth_fail");
}

} // namespace aw::smlq_sfw::core
