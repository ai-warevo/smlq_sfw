#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/types.hpp"

#include "tg_channel_factory.hpp"

#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

/* Tests that do NOT require a real TDLib session or real updates. */

namespace {

constexpr int kTraceThreads = 8;
constexpr int kTraceIdsPerThread = 256;

/* One source shared by every thread: the mutex inside it is the only thing keeping the engine state consistent.
   Each thread writes into its own vector so the test itself has no shared mutable state. */
std::vector<std::vector<std::string>> generate_trace_ids_concurrently() {
    aw::smlq_sfw::channel_tg::RandomTraceIdSource source;
    std::vector<std::vector<std::string>> per_thread(kTraceThreads);
    std::vector<std::thread> threads;
    threads.reserve(kTraceThreads);
    for (auto& out : per_thread) {
        threads.emplace_back([&source, &out]() {
            out.reserve(kTraceIdsPerThread);
            for (int i = 0; i < kTraceIdsPerThread; ++i) {
                out.push_back(source());
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }
    return per_thread;
}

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

/* Every thread draws from the same source at once; without the guard inside it the engine state would interleave
   and hand out a repeated or malformed id. */
TEST_CASE("channel_tg: random trace ids are unique and well-formed when generated from many threads",
          "[channel_tg][trace][concurrency]") {
    const auto per_thread = generate_trace_ids_concurrently();

    std::unordered_set<std::string> unique;
    for (const auto& ids : per_thread) {
        REQUIRE(ids.size() == kTraceIdsPerThread);
        for (const auto& id : ids) {
            REQUIRE(is_valid_trace_id(id));
            unique.insert(id);
        }
    }
    /* 64 random bits per id: a collision is a corrupted engine, not bad luck (birthday bound ~1e-13). */
    REQUIRE(unique.size() == kTraceThreads * kTraceIdsPerThread);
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
