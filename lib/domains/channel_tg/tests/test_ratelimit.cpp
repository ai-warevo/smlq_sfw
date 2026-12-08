/** @file test_ratelimit.cpp Every bucket: per sender, per chat, process-wide, the 429 pause */

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/trace_id.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>
#include <fmt/core.h>

#include <chrono>
#include <memory>
#include <string>

namespace td_api = td::td_api;
using aw::smlq_sfw::core::SendStatus;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::TraceId;
using aw::smlq_sfw::core::channel::MessageReceivedEvent;

namespace {

/* The fixture's names, as declarations: the lint forbids a using-directive and the header's namespace keeps them
   out of every other includer. */
using channel_tg_test::Fixture;
using channel_tg_test::husband_config;
using channel_tg_test::kChat;
using channel_tg_test::kFriend;
using channel_tg_test::kHusband;
using channel_tg_test::LogCapture;

TEST_CASE("channel_tg: contact burst is throttled", "[channel_tg][ratelimit][RULE-RATE-01]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed_n(kFriend, 10);
    REQUIRE(f.published().size() == 3); /* default contact burst */
}

TEST_CASE("channel_tg: contact quota refills over time", "[channel_tg][ratelimit][RULE-RATE-01]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed_n(kFriend, 5);
    REQUIRE(f.published().size() == 3);

    f.clock->advance(std::chrono::milliseconds(2900)); /* just under one 3s refill period */
    f.feed_n(kFriend, 1);
    REQUIRE(f.published().size() == 3);

    f.clock->advance(std::chrono::milliseconds(200));
    f.feed_n(kFriend, 1);
    REQUIRE(f.published().size() == 4);
}

TEST_CASE("channel_tg: husband gets a high quota but is still bounded", "[channel_tg][ratelimit][RULE-RATE-01]") {
    Fixture f;
    f.authorize();
    f.feed_n(kHusband, 20);
    REQUIRE(f.published().size() == 20);
    f.feed_n(kHusband, 5); /* beyond burst: loop protection */
    REQUIRE(f.published().size() == 20);
}

TEST_CASE("channel_tg: sender buckets are independent", "[channel_tg][ratelimit][RULE-RATE-01]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed_n(kFriend, 10);
    f.feed_n(kHusband, 5);
    REQUIRE(f.published().size() == 8);
    REQUIRE(std::ranges::count(f.published(), kHusband,
                               [](const MessageReceivedEvent& e) { return e.message.sender_user_id; }) == 5);
}

TEST_CASE("channel_tg: throttled messages emit no read receipt", "[channel_tg][ratelimit][RULE-RATE-02]") {
    LogCapture logs;
    Fixture f;
    f.load_contacts({kFriend});
    f.feed_n(kFriend, 8); /* 3 accepted, 5 throttled: only the accepted ones ask for a receipt */
    REQUIRE(f.published().size() == 3);
    REQUIRE(f.count_sent(td_api::viewMessages::ID) == 3);

    /* Receipts share the global ceiling with sends: 20 tokens, 3 spent above. Two sends to each of eight chats
       (the per-chat burst) and one more spend the rest. */
    f.authorize();
    f.td->clear_sent();
    for (std::int64_t chat = 1000; chat < 1008; ++chat) {
        f.send_to(chat);
        f.send_to(chat);
    }
    f.send_to(1008);
    REQUIRE(f.count_sent(td_api::sendMessage::ID) == 17);

    /* Out of tokens, an accepted message is still published; only its receipt is skipped (fire-and-forget). */
    f.td->clear_sent();
    f.feed(f.make_msg(kChat, kHusband, "no token"));
    REQUIRE(f.published().size() == 4);
    REQUIRE(f.td->sent_function_ids().empty());
    const auto line = logs.line_containing("viewMessages dropped");
    REQUIRE(line.contains("error_code=103 (channel_rate_limit)"));
    REQUIRE(line.contains("global ceiling"));

    /* One token every 3 s: the next receipt goes through. */
    f.clock->advance(std::chrono::seconds(3));
    f.feed(f.make_msg(kChat, kHusband, "again"));
    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::viewMessages::ID});
}

/* The per-chat bucket: two replies at once, then one every 3 s, independent per chat. A drop is logged under the
   command's trace with the stable rate-limit code and counted as a dropped send. */
TEST_CASE("channel_tg: sendMessage is limited per chat", "[channel_tg][ratelimit][log][RULE-RATE-03]") {
    LogCapture logs;
    Fixture f;
    f.authorize();
    f.td->clear_sent();

    SECTION("burst 2, then one token every 3 s") {
        f.send_to(kChat);
        f.send_to(kChat);
        f.send_to(kChat, "feedfacefeedface");
        REQUIRE(f.count_sent(td_api::sendMessage::ID) == 2);
        REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::dropped});
        const auto line = logs.line_containing("sendMessage dropped");
        REQUIRE(line.contains("trace_id=feedfacefeedface"));
        REQUIRE(line.contains(fmt::format("chat_id={}", kChat)));
        REQUIRE(line.contains("error_code=103 (channel_rate_limit)"));
        REQUIRE(line.contains("chat quota"));

        f.clock->advance(std::chrono::milliseconds(2900)); /* just under one refill period */
        f.send_to(kChat);
        REQUIRE(f.count_sent(td_api::sendMessage::ID) == 2);
        f.clock->advance(std::chrono::milliseconds(200));
        f.send_to(kChat);
        REQUIRE(f.count_sent(td_api::sendMessage::ID) == 3);
    }

    SECTION("chats have independent quotas") {
        f.send_to(kChat);
        f.send_to(kChat);
        f.send_to(kChat); /* over its own quota */
        f.send_to(kChat + 1);
        f.send_to(kChat + 1);
        f.send_to(kChat + 1); /* so is this one */
        REQUIRE(f.sends_to(kChat) == 2);
        REQUIRE(f.sends_to(kChat + 1) == 2);
        REQUIRE(f.count_sent(td_api::sendMessage::ID) == 4);
    }
}

TEST_CASE("channel_tg: the per-chat quota comes from telegram.message_rate", "[channel_tg][ratelimit][RULE-RATE-03]") {
    TelegramConfig config = husband_config();
    config.message_rate = {5.0, 1.0};
    Fixture f{std::move(config)};
    f.authorize();
    f.td->clear_sent();
    for (int i = 0; i < 10; ++i)
        f.send_x();
    REQUIRE(f.count_sent(td_api::sendMessage::ID) == 5);
    f.clock->advance(std::chrono::milliseconds(999));
    f.send_x();
    REQUIRE(f.count_sent(td_api::sendMessage::ID) == 5);
    f.clock->advance(std::chrono::milliseconds(2));
    f.send_x();
    REQUIRE(f.count_sent(td_api::sendMessage::ID) == 6);
}

TEST_CASE("channel_tg: global outbound ceiling and 429 cooldown",
          "[channel_tg][ratelimit][RULE-RATE-04][RULE-RATE-05][RULE-RATE-06]") {
    LogCapture logs;
    Fixture f;
    f.authorize();
    f.td->clear_sent();
    const auto sends = [&]() { return f.count_sent(td_api::sendMessage::ID); };
    constexpr std::int64_t kFirst = 1000; /* one send per chat: only the ceiling, never a chat's burst, can refuse */

    SECTION("ceiling blocks after burst and refills one token every 3 s") {
        for (std::int64_t chat = kFirst; chat < kFirst + 25; ++chat)
            f.send_to(chat);
        REQUIRE(sends() == 20);
        /* A chat that still has its own quota is held back by the ceiling alone. */
        f.send_to(kFirst);
        REQUIRE(sends() == 20);
        REQUIRE(logs.line_containing("sendMessage dropped").contains("global ceiling"));

        f.clock->advance(std::chrono::milliseconds(2999));
        f.send_to(kFirst);
        REQUIRE(sends() == 20);
        f.clock->advance(std::chrono::milliseconds(2));
        f.send_to(kFirst);
        REQUIRE(sends() == 21);
    }
    SECTION("429 retry-after pauses outbound until it elapses") {
        f.send_x();
        REQUIRE(sends() == 1);
        f.td->respond<td_api::sendMessage>(td_api::make_object<td_api::error>(429, "Too Many Requests: retry after 5"));
        f.settle();
        f.send_x();
        REQUIRE(sends() == 1);
        f.clock->advance(std::chrono::seconds(4));
        f.send_x();
        REQUIRE(sends() == 1);
        f.clock->advance(std::chrono::seconds(2));
        f.send_x();
        REQUIRE(sends() == 2);
    }
    SECTION("a shorter 429 answering an earlier request never lifts a longer wait") {
        f.send_to(kFirst);
        f.send_to(kFirst + 1);
        f.td->respond<td_api::sendMessage>(
            td_api::make_object<td_api::error>(429, "Too Many Requests: retry after 10"));
        f.td->respond<td_api::sendMessage>(td_api::make_object<td_api::error>(429, "Too Many Requests: retry after 2"));
        f.settle();
        f.clock->advance(std::chrono::seconds(9));
        f.send_to(kFirst + 2);
        REQUIRE(sends() == 2);
        f.clock->advance(std::chrono::seconds(2));
        f.send_to(kFirst + 2);
        REQUIRE(sends() == 3);
    }
    SECTION("429 without a number falls back to a default cooldown") {
        f.send_x();
        f.td->respond<td_api::sendMessage>(td_api::make_object<td_api::error>(429, "Too Many Requests"));
        f.settle();
        f.clock->advance(std::chrono::seconds(10));
        f.send_x();
        REQUIRE(sends() == 1);
        f.clock->advance(std::chrono::seconds(25));
        f.send_x();
        REQUIRE(sends() == 2);
    }
    SECTION("a retry-after beyond an hour is capped, so one 429 cannot silence the bot for years") {
        f.send_x();
        REQUIRE(sends() == 1);
        f.td->respond<td_api::sendMessage>(
            td_api::make_object<td_api::error>(429, "Too Many Requests: retry after 2147483647"));
        f.settle();
        /* The number is Telegram's; the pause is the limiter's, and the log says which. */
        REQUIRE_FALSE(logs.line_containing(spdlog::level::warn, "capped at 1h").empty());

        f.clock->advance(std::chrono::seconds(3599));
        f.send_x();
        REQUIRE(sends() == 1);
        f.clock->advance(std::chrono::seconds(2));
        f.send_x();
        REQUIRE(sends() == 2);
    }
}

/* A bucket exists only because the allowlist let its sender through, so it follows the allowlist: a removed contact
   loses his spent quota when he is removed — as TDLib reports it — and starts clean when he is added back, while the
   husband, never on the contact list, keeps his. */
TEST_CASE("channel_tg: a sender's bucket follows the allowlist", "[channel_tg][ratelimit][RULE-RATE-01]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed_n(kFriend, 10);  /* 3 published; his bucket is spent */
    f.feed_n(kHusband, 20); /* and so is the husband's */
    REQUIRE(f.published().size() == 23);

    f.contact_change(kFriend, false);
    f.contact_change(kFriend, true);
    REQUIRE(f.feed_accepts(kChat, kFriend, "back"));               /* a fresh bucket, so his burst is back */
    REQUIRE_FALSE(f.feed_accepts(kChat, kHusband, "still spent")); /* the husband's was not pruned with him */
}

} // namespace
