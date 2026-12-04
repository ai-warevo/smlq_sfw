#include "core/channel/events.hpp"
#include "core/types.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <string>

/* Tests that do NOT require a real TDLib session or real updates. */

namespace {

/* Replicate the trace_id generation contract: 16 lowercase hex chars */
bool is_valid_trace_id(const std::string& id) {
    if (id.size() != 16) return false;
    return std::ranges::all_of(id, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

} // namespace

TEST_CASE("channel_tg: trace_id format contract", "[channel_tg][trace]") {
    /* Any valid trace_id must be exactly 16 lowercase hex chars */
    REQUIRE(is_valid_trace_id("0123456789abcdef"));
    REQUIRE_FALSE(is_valid_trace_id("0123456789ABCDEF"));  // uppercase invalid
    REQUIRE_FALSE(is_valid_trace_id("0123456789abcde"));   // too short
    REQUIRE_FALSE(is_valid_trace_id("0123456789abcdef0")); // too long
    REQUIRE_FALSE(is_valid_trace_id("0123456789abcdeg"));  // invalid char
}

TEST_CASE("channel_tg: MessageReceivedEvent trace propagation", "[channel_tg][events]") {
    aw::smlq_sfw::core::channel::MessageReceivedEvent evt;
    evt.trace_id = "fedcba9876543210";
    evt.message.chat_id = 42;
    evt.message.message_id = 7;
    evt.message.text = "hello";

    /* trace_id must survive struct copy */
    auto copy = evt;
    REQUIRE(copy.trace_id == evt.trace_id);
    REQUIRE(copy.message.chat_id == 42);
}

TEST_CASE("channel_tg: SendMessageCommand carries reply_to", "[channel_tg][events]") {
    aw::smlq_sfw::core::channel::SendMessageCommand cmd;
    cmd.trace_id = "fedcba9876543210";
    cmd.message.chat_id = 42;
    cmd.message.text = "Echo: hello";
    cmd.message.reply_to_message_id = 7;

    REQUIRE(cmd.message.reply_to_message_id.has_value());
    REQUIRE(cmd.message.reply_to_message_id.value() == 7);
    REQUIRE(is_valid_trace_id(cmd.trace_id));
}
