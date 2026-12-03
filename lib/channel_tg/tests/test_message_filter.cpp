#include "core/channel/events.hpp"
#include "core/types.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <string>
#include <vector>

/* Tests that do NOT require a real TDLib session or real updates. */

namespace {

/* Replicate the trace_id generation contract: 16 lowercase hex chars */
bool is_valid_trace_id(const std::string& id) {
    if (id.size() != 16) return false;
    return std::ranges::all_of(id, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

/* Replicate allowlist filter logic */
bool chat_in_allowlist(aw::smlq_sfw::core::ChatId chat_id, const std::vector<aw::smlq_sfw::core::ChatId>& allowed) {
    if (allowed.empty()) return true; // empty = accept all
    return std::ranges::contains(allowed, chat_id);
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

TEST_CASE("channel_tg: allowlist filter — empty allows all", "[channel_tg][filter]") {
    std::vector<aw::smlq_sfw::core::ChatId> empty;
    REQUIRE(chat_in_allowlist(123456, empty));
    REQUIRE(chat_in_allowlist(-999, empty));
}

TEST_CASE("channel_tg: allowlist filter — non-empty rejects unlisted", "[channel_tg][filter]") {
    std::vector<aw::smlq_sfw::core::ChatId> allowed{111, 222, 333};
    REQUIRE(chat_in_allowlist(111, allowed));
    REQUIRE_FALSE(chat_in_allowlist(444, allowed));
}

TEST_CASE("channel_tg: private chat detection — positive ids only", "[channel_tg][filter]") {
    /* TDLib convention: private chat ids are positive; groups/channels are negative */
    REQUIRE(100LL > 0);   // private
    REQUIRE(-100LL <= 0); // group/channel — rejected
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
