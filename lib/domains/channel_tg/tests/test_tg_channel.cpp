#include "channel_tg/tg_channel.hpp"

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/trace_id.hpp"
#include "smlq_sfw/build_info.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>
#include <fmt/core.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <thread>
#include <vector>

namespace td_api = td::td_api;
namespace ctg = aw::smlq_sfw::channel_tg;
namespace testing = aw::smlq_sfw::channel_tg::testing;
using aw::smlq_sfw::core::ChatId;
using aw::smlq_sfw::core::ConnectionState;
using aw::smlq_sfw::core::ErrorCode;
using aw::smlq_sfw::core::ReceiveStatus;
using aw::smlq_sfw::core::SendStatus;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::TraceId;
using aw::smlq_sfw::core::channel::Attachment;
using aw::smlq_sfw::core::channel::MediaKind;
using aw::smlq_sfw::core::channel::MessageReceivedEvent;
using aw::smlq_sfw::core::channel::OutgoingMessage;
using aw::smlq_sfw::core::channel::SendMessageCommand;

namespace {

/* The fixture's names, as declarations: the lint forbids a using-directive and the header's namespace keeps them
   out of every other includer. */
using channel_tg_test::code_points;
using channel_tg_test::Fixture;
using channel_tg_test::husband_config;
using channel_tg_test::kAstral;
using channel_tg_test::kChat;
using channel_tg_test::kFriend;
using channel_tg_test::kHusband;
using channel_tg_test::kLimit;
using channel_tg_test::kSelf;
using channel_tg_test::kTwoByte;
using channel_tg_test::kWait;
using channel_tg_test::LogCapture;
using channel_tg_test::make_user;
using channel_tg_test::no_console;
using channel_tg_test::receive_limit_config;
using channel_tg_test::reply_of;
using channel_tg_test::text_of;

TEST_CASE("channel_tg: query responses", "[channel_tg][response]") {
    Fixture f;

    SECTION("contacts include the husband on top of the loaded set") {
        f.load_contacts({1, 2, 3});
        for (const auto id : {std::int64_t{1}, std::int64_t{2}, std::int64_t{3}, kHusband})
            REQUIRE(f.feed_accepts(kChat, id, "hi"));
        REQUIRE_FALSE(f.feed_accepts(kChat, 999, "hi"));
    }
    SECTION("an error for an unrelated request leaves the channel working") {
        f.authorize();
        f.td->respond<td_api::getMe>(td_api::make_object<td_api::error>(400, "bad"));
        f.settle();
        REQUIRE(f.feed_accepts(kChat, kHusband, "hi"));
    }
    /* Dispatch is by what was asked: a payload of the right type for some other request is dropped, not applied. */
    SECTION("a user object answering getContacts does not become the own id") {
        f.authorize();
        f.td->respond<td_api::getContacts>(make_user(kHusband));
        f.settle();
        REQUIRE(f.feed_accepts(kChat, kHusband, "hi"));
    }
    SECTION("a users object answering getMe does not open the allowlist") {
        f.authorize();
        f.td->respond<td_api::getMe>(td_api::make_object<td_api::users>(1, std::vector<std::int64_t>{kFriend}));
        f.settle();
        REQUIRE_FALSE(f.feed_accepts(kChat, kFriend, "hi"));
    }
    SECTION("unknown result type ignored") {
        f.authorize();
        f.td->push_response(4, td_api::make_object<td_api::ok>());
        f.settle();
        REQUIRE(f.feed_accepts(kChat, kHusband, "hi"));
    }
    SECTION("null result ignored") {
        f.td->push_response(1, nullptr);
        f.settle();
        REQUIRE(f.td->sent_function_ids().empty());
    }
}

/* The outbound half of the adapter acts on a real account: chat, text and reply target are asserted exactly. */
TEST_CASE("channel_tg: send builds sendMessage with chat and text, no reply", "[channel_tg][send]") {
    Fixture f;
    f.authorize();
    f.td->clear_sent();

    OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "plain";
    f.send(std::move(m));

    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::sendMessage::ID});
    REQUIRE(f.td->with_request<td_api::sendMessage>([&](const td_api::sendMessage& s) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI; other content fails
        const auto& text = static_cast<const td_api::inputMessageText&>(*s.input_message_content_);
        return s.chat_id_ == kChat && text.text_->text_ == "plain" && s.reply_to_ == nullptr;
    }));
}

TEST_CASE("channel_tg: send with reply_to_message_id targets that message", "[channel_tg][send]") {
    Fixture f;
    f.authorize();

    OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "answer";
    m.reply_to_message_id = 9;
    f.send(std::move(m));

    REQUIRE(f.td->with_request<td_api::sendMessage>([&](const td_api::sendMessage& s) {
        if (!s.reply_to_ || s.reply_to_->get_id() != td_api::inputMessageReplyToMessage::ID) return false;
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        return static_cast<const td_api::inputMessageReplyToMessage&>(*s.reply_to_).message_id_ == 9;
    }));
}

/* Telegram's limits are enforced where they are known, at the send boundary, for every publisher — and a command
   that cannot be sent as asked never reaches TDLib in part. */
TEST_CASE("channel_tg: an empty text is rejected before it reaches TDLib", "[channel_tg][send][log]") {
    LogCapture logs;
    Fixture f;

    OutgoingMessage m;
    m.chat_id = kChat;
    m.reply_to_message_id = 9;
    f.send(std::move(m));
    REQUIRE(f.td->sent_function_ids().empty());
    REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::dropped});
    const auto line = logs.line_containing(spdlog::level::err, "sendMessage rejected");
    REQUIRE(line.contains("trace_id=0123456789abcdef"));
    REQUIRE(line.contains(fmt::format("chat_id={}", kChat)));
    REQUIRE(line.contains("error_code=104 (channel_send_fail)"));
    REQUIRE(line.contains("empty text"));

    SECTION("also once authorized") {
        f.authorize();
        f.td->clear_sent();
        OutgoingMessage again;
        again.chat_id = kChat;
        again.text = "";
        f.send(std::move(again));
        REQUIRE(f.td->sent_function_ids().empty());
        REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::dropped, SendStatus::dropped});
    }
}

TEST_CASE("channel_tg: a send with attachments is rejected whole, never sent without them", "[channel_tg][send][log]") {
    LogCapture logs;
    Fixture f;
    f.authorize();
    f.td->clear_sent();

    OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "look";
    m.attachments.push_back(Attachment{MediaKind::photo, "/tmp/cat.jpg"});
    f.send(std::move(m));
    REQUIRE(f.td->sent_function_ids().empty());
    REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::dropped});
    const auto line = logs.line_containing(spdlog::level::err, "sendMessage rejected");
    REQUIRE(line.contains("trace_id=0123456789abcdef"));
    REQUIRE(line.contains("error_code=104 (channel_send_fail)"));
    REQUIRE(line.contains("1 attachment(s)"));
}

/* A text within Telegram's limit is one message, untouched. */
TEST_CASE("channel_tg: a text of exactly 4096 characters is sent as one message", "[channel_tg][send]") {
    Fixture f;
    f.authorize();
    f.td->clear_sent();

    OutgoingMessage m;
    m.chat_id = kChat;
    m.text = std::string(kLimit, 'a');
    f.send(std::move(m));
    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::sendMessage::ID});
    REQUIRE(f.td->collect<td_api::sendMessage>(text_of) == std::vector<std::string>{std::string(kLimit, 'a')});
}

/* Over the limit the text goes out as consecutive messages: nothing lost, nothing repeated, every part within the
   limit, and the cut never inside a character. */
TEST_CASE("channel_tg: a text over Telegram's limit is split into consecutive messages", "[channel_tg][send]") {
    Fixture f;
    f.authorize();
    f.td->clear_sent();

    /* Sends `text` and returns the parts, after checking what every split must preserve. */
    const auto parts_of = [&](std::string text) {
        OutgoingMessage m;
        m.chat_id = kChat;
        m.text = text;
        f.send(std::move(m));
        auto parts = f.td->collect<td_api::sendMessage>(text_of);
        std::string joined;
        for (const auto& part : parts) {
            REQUIRE(!part.empty());
            REQUIRE(code_points(part) <= kLimit);
            joined += part;
        }
        REQUIRE(joined == text);
        REQUIRE(std::ranges::all_of(
            f.td->collect<td_api::sendMessage>([](const td_api::sendMessage& s) { return s.chat_id_; }),
            [](std::int64_t chat) { return chat == kChat; }));
        return parts;
    };

    SECTION("4097 characters: 4096 and 1") {
        REQUIRE(parts_of(std::string(kLimit + 1, 'a')) ==
                std::vector<std::string>{std::string(kLimit, 'a'), std::string(1, 'a')});
    }
    SECTION("a two-byte character at the cut stays whole") {
        /* 4095 a's and é make exactly 4096 characters — 4097 bytes; the cut falls after é, not inside it. */
        REQUIRE(parts_of(std::string(kLimit - 1, 'a') + std::string(kTwoByte) + "b") ==
                std::vector<std::string>{std::string(kLimit - 1, 'a') + std::string(kTwoByte), "b"});
    }
    SECTION("an astral character counts as the two UTF-16 units Telegram counts") {
        /* 4095 a's and U+1F600 would be 4097 units, so the emoji opens the second part. */
        REQUIRE(parts_of(std::string(kLimit - 1, 'a') + std::string(kAstral) + "b") ==
                std::vector<std::string>{std::string(kLimit - 1, 'a'), std::string(kAstral) + "b"});
    }
    SECTION("all multi-byte: 4096 of them, then one more") {
        std::string text;
        for (std::size_t i = 0; i <= kLimit; ++i)
            text += kTwoByte;
        std::string full;
        for (std::size_t i = 0; i < kLimit; ++i)
            full += kTwoByte;
        REQUIRE(parts_of(text) == std::vector<std::string>{full, std::string(kTwoByte)});
    }
}

/* The echo of a message at the limit is "Echo: " plus 4096 characters — the shape Telegram refused every time.
   It goes out as two messages, the first the reply, and the husband reads it whole. */
TEST_CASE("channel_tg: the echo of a 4096-character message is delivered whole", "[channel_tg][send][log]") {
    LogCapture logs;
    Fixture f;
    f.authorize();
    f.td->clear_sent();

    OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "Echo: " + std::string(kLimit, 'a');
    m.reply_to_message_id = 9;
    f.send(std::move(m));

    REQUIRE(f.td->collect<td_api::sendMessage>(text_of) ==
            std::vector<std::string>{"Echo: " + std::string(kLimit - 6, 'a'), std::string(6, 'a')});
    REQUIRE(f.td->collect<td_api::sendMessage>(reply_of) == std::vector<std::optional<std::int64_t>>{9, std::nullopt});
    const auto line = logs.line_containing(spdlog::level::debug, "sending in 2 parts");
    REQUIRE(line.contains("trace_id=0123456789abcdef"));
    REQUIRE(line.contains(fmt::format("chat_id={}", kChat)));
}

TEST_CASE("channel_tg: send_typing sends a typing action to the chat", "[channel_tg][send]") {
    Fixture f;
    f.authorize();

    f.send_typing(kChat);

    REQUIRE(f.td->with_request<td_api::sendChatAction>([&](const td_api::sendChatAction& a) {
        return a.chat_id_ == kChat && a.action_ && a.action_->get_id() == td_api::chatActionTyping::ID;
    }));
}

/* The subscriptions are the only way in, and stop() cancels them before anything else: a command that a late Brain
   task publishes during shutdown must not be queued on a client whose receive loop is already gone. The close is
   the one request stop() itself makes. */
TEST_CASE("channel_tg: a command published after stop() began never reaches the client", "[channel_tg][send]") {
    Fixture f;
    f.authorize();
    f.td->clear_sent();

    f.channel->stop().wait();
    f.bus->publish(SendMessageCommand{
        "0123456789abcdef",
        OutgoingMessage{.chat_id = kChat, .text = "late", .reply_to_message_id = std::nullopt, .attachments = {}}});
    f.bus->drain().wait();

    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::close::ID});
    /* The destructor's stop() is a logged no-op; the channel is already down. */
}

TEST_CASE("channel_tg: contact burst is throttled", "[channel_tg][ratelimit]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed_n(kFriend, 10);
    REQUIRE(f.published().size() == 3); /* default contact burst */
}

TEST_CASE("channel_tg: contact quota refills over time", "[channel_tg][ratelimit]") {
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

TEST_CASE("channel_tg: husband gets a high quota but is still bounded", "[channel_tg][ratelimit]") {
    Fixture f;
    f.authorize();
    f.feed_n(kHusband, 20);
    REQUIRE(f.published().size() == 20);
    f.feed_n(kHusband, 5); /* beyond burst: loop protection */
    REQUIRE(f.published().size() == 20);
}

TEST_CASE("channel_tg: sender buckets are independent", "[channel_tg][ratelimit]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed_n(kFriend, 10);
    f.feed_n(kHusband, 5);
    REQUIRE(f.published().size() == 8);
    REQUIRE(std::ranges::count(f.published(), kHusband,
                               [](const MessageReceivedEvent& e) { return e.message.sender_user_id; }) == 5);
}

TEST_CASE("channel_tg: throttled messages emit no read receipt", "[channel_tg][ratelimit]") {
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
TEST_CASE("channel_tg: sendMessage is limited per chat", "[channel_tg][ratelimit][log]") {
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

TEST_CASE("channel_tg: the per-chat quota comes from telegram.message_rate", "[channel_tg][ratelimit]") {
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

TEST_CASE("channel_tg: global outbound ceiling and 429 cooldown", "[channel_tg][ratelimit]") {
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
}

TEST_CASE("channel_tg: auth state is reported to telemetry", "[channel_tg][telemetry]") {
    Fixture f;
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.auth(td_api::make_object<td_api::authorizationStateLoggingOut>());
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.push_state(td_api::make_object<td_api::authorizationStateClosed>());
    REQUIRE(f.wait_for_errors(1));
    /* stop() joins the loop, whose exit reports one final "unauthorized" whatever TDLib last said. */
    f.channel->stop().wait();
    REQUIRE(f.telemetry->auth() == std::vector<bool>{true, false, true, false, false});
}

/* A rejected request is attributed to the command that caused it: kind, trace, chat and the core code are in one
   Error line, and a flood wait is named as such. */
TEST_CASE("channel_tg: a rejected sendMessage is logged with its trace, chat and code", "[channel_tg][send][log]") {
    LogCapture logs;
    Fixture f;
    f.authorize();

    SECTION("a refused send") {
        f.send_x(); /* trace 0123456789abcdef to kChat */
        f.td->respond<td_api::sendMessage>(td_api::make_object<td_api::error>(403, "CHAT_WRITE_FORBIDDEN"));
        f.settle();
        const auto line = logs.line_containing("sendMessage rejected");
        REQUIRE(line.contains("trace_id=0123456789abcdef"));
        REQUIRE(line.contains(fmt::format("chat_id={}", kChat)));
        REQUIRE(line.contains("error_code=104 (channel_send_fail)"));
        REQUIRE(line.contains("tdlib code 403 CHAT_WRITE_FORBIDDEN"));
    }
    SECTION("a flood wait on a send") {
        f.send_x();
        f.td->respond<td_api::sendMessage>(td_api::make_object<td_api::error>(429, "Too Many Requests: retry after 7"));
        f.settle();
        REQUIRE(logs.line_containing("sendMessage rejected").contains("error_code=103 (channel_rate_limit)"));
        REQUIRE(logs.line_containing("flood-wait on sendMessage").contains("retry after 7"));
    }
}

/* The outcome of a sent message arrives later as an update keyed by the provisional message sendMessage answered
   with; the trace the command carried is what the outcome is logged under, for success and failure alike. */
TEST_CASE("channel_tg: a delivery outcome is logged under the trace it was sent with", "[channel_tg][send][log]") {
    LogCapture logs;
    Fixture f;
    f.authorize();
    /* Sends one message under `trace` and answers the sendMessage with a provisional message, as TDLib does. */
    const auto send_and_answer = [&](TraceId trace, std::int64_t provisional_id) {
        OutgoingMessage m;
        m.chat_id = kChat;
        m.text = "x";
        f.send(std::move(m), std::move(trace));
        auto provisional = f.make_msg(kChat, kSelf, "x", true);
        provisional->id_ = provisional_id;
        f.td->respond<td_api::sendMessage>(std::move(provisional));
        f.settle();
    };

    SECTION("updateMessageSendFailed") {
        send_and_answer("feedfacefeedface", -1);
        f.td->push_update(td_api::make_object<td_api::updateMessageSendFailed>(
            f.make_msg(kChat, kSelf, "x", true), -1, td_api::make_object<td_api::error>(400, "SEND_FAILED")));
        f.settle();
        const auto line = logs.line_containing("message send failed");
        REQUIRE(line.contains("trace_id=feedfacefeedface"));
        REQUIRE(line.contains(fmt::format("chat_id={}", kChat)));
        REQUIRE(line.contains("error_code=104 (channel_send_fail)"));
        REQUIRE(line.contains("tdlib code 400 SEND_FAILED"));
        REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::error});
    }
    SECTION("updateMessageSendSucceeded") {
        send_and_answer("feedfacefeedface", -1);
        f.td->push_update(
            td_api::make_object<td_api::updateMessageSendSucceeded>(f.make_msg(kChat, kSelf, "x", true), -1));
        f.settle();
        REQUIRE(logs.line_containing("message send succeeded").contains("trace_id=feedfacefeedface"));
        REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::ok});
    }
    SECTION("an outcome without a provisional answer has no trace, but is counted") {
        f.td->push_update(td_api::make_object<td_api::updateMessageSendFailed>(
            f.make_msg(kChat, kSelf, "x", true), -5, td_api::make_object<td_api::error>(400, "SEND_FAILED")));
        f.settle();
        REQUIRE(logs.line_containing("message send failed").contains("trace_id= error_code="));
        REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::error});
    }
}

TEST_CASE("channel_tg: send outcomes are counted", "[channel_tg][telemetry]") {
    Fixture f;
    f.send_x(); /* not authorized */
    f.td->push_update(td_api::make_object<td_api::updateMessageSendSucceeded>(nullptr, 1));
    f.td->push_update(td_api::make_object<td_api::updateMessageSendFailed>(
        nullptr, 2, td_api::make_object<td_api::error>(400, "bad")));
    f.settle();
    REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::dropped, SendStatus::ok, SendStatus::error});
}

TEST_CASE("channel_tg: logout publishes a terminal ChannelErrorEvent once", "[channel_tg][terminal]") {
    Fixture f;
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    REQUIRE(f.reported_errors().empty());

    f.auth(td_api::make_object<td_api::authorizationStateLoggingOut>());
    REQUIRE(f.reported_errors().size() == 1);
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);

    /* TDLib follows a logout with Closed; the root cause was already reported and the loop exit never adds one. */
    f.push_state(td_api::make_object<td_api::authorizationStateClosed>());
    f.channel->stop().wait();
    REQUIRE(f.reported_errors().size() == 1);
}

TEST_CASE("channel_tg: unexpected Closed publishes channel_connection_fail", "[channel_tg][terminal]") {
    Fixture f;
    f.push_state(td_api::make_object<td_api::authorizationStateClosed>());
    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_connection_fail);
    REQUIRE_FALSE(f.reported_errors().at(0).message.empty());

    /* Closed ends the receive loop: nothing is sent for a state that arrives afterwards. */
    f.push_state(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
    REQUIRE_FALSE(f.td->wait_for_function(td_api::setTdlibParameters::ID, std::chrono::milliseconds{100}));
    f.channel->stop().wait();
    REQUIRE(f.telemetry->auth().back() == false);
}

TEST_CASE("channel_tg: late auth states after a voluntary stop() raise no error event", "[channel_tg][terminal]") {
    Fixture f;
    f.channel->stop().wait();
    f.push_state(td_api::make_object<td_api::authorizationStateClosed>());
    f.push_state(td_api::make_object<td_api::authorizationStateLoggingOut>());
    REQUIRE_FALSE(f.td->wait_idle(std::chrono::milliseconds{100})); /* nobody is receiving any more */
    REQUIRE(f.reported_errors().empty());
}

/* The receive loop is its own exception boundary: what the bus refuses must not end the loop, and what the loop
   cannot get through telegram.receive_failure_limit times in a row must end the channel. RefusingBus stands in for a
   transport that cannot carry MessageReceivedEvent; every other event, the terminal one included, still reaches its
   subscriber. */
TEST_CASE("channel_tg: a publish the bus refuses is logged and the next update is still processed",
          "[channel_tg][receive]") {
    LogCapture logs;
    auto bus = std::make_shared<testing::RefusingBus>();
    Fixture f{receive_limit_config(3),      no_console(), [](const std::string&) -> int { return 0; }, false,
              std::chrono::milliseconds{0}, bus};
    f.authorize();

    auto kind = testing::RefusingBus::Refusal::logic_error;
    std::string_view cause = "publish refused by the test";
    SECTION("a std::exception is named") {}
    SECTION("an exception that is not a std::exception is named as such") {
        kind = testing::RefusingBus::Refusal::unknown;
        cause = "unknown exception";
    }

    bus->refuse<MessageReceivedEvent>(kind);
    f.feed(f.make_msg(kChat, kHusband, "one"));
    f.feed(f.make_msg(kChat, kHusband, "two"));
    /* Both went through the handler up to the publish — the read receipt precedes it — and neither reached the bus. */
    REQUIRE(f.count_sent(td_api::viewMessages::ID) == 2);
    REQUIRE(f.published().empty());
    const auto first = logs.line_containing(spdlog::level::err, "failure 1/3");
    REQUIRE(first.contains("channel_tg: receive iteration failed"));
    REQUIRE(first.contains("error_code=201 (bus_publish_fail)"));
    REQUIRE(first.contains(fmt::format("req=0 object_id={}", td_api::updateNewMessage::ID)));
    REQUIRE(first.contains(cause));
    REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "failure 2/3").empty());
    REQUIRE(f.reported_errors().empty());

    /* Repaired: the next update is published like any other... */
    bus->allow();
    f.feed(f.make_msg(kChat, kHusband, "three"));
    REQUIRE(f.published().size() == 1);
    REQUIRE(f.published().at(0).message.text == "three");
    /* ...and the streak starts over: the next refusal is 1/3 again, not the terminal 3/3. */
    bus->refuse<MessageReceivedEvent>(kind);
    f.feed(f.make_msg(kChat, kHusband, "four"));
    const auto failures =
        logs.lines() |
        std::views::filter([](const std::string& l) { return l.contains("channel_tg: receive iteration failed"); }) |
        std::ranges::to<std::vector>();
    REQUIRE(failures.size() == 3);
    REQUIRE(failures.back().contains("failure 1/3"));
    REQUIRE(f.reported_errors().empty());
}

TEST_CASE("channel_tg: receive_failure_limit failures in a row are terminal, once", "[channel_tg][terminal][receive]") {
    LogCapture logs;
    auto bus = std::make_shared<testing::RefusingBus>();
    Fixture f{receive_limit_config(2),      no_console(), [](const std::string&) -> int { return 0; }, false,
              std::chrono::milliseconds{0}, bus};
    f.authorize();
    bus->refuse<MessageReceivedEvent>(testing::RefusingBus::Refusal::logic_error);
    f.feed(f.make_msg(kChat, kHusband, "one"));
    REQUIRE(f.reported_errors().empty());

    /* The second failure in a row is the limit: the channel is terminal, exactly once, under the logged code. */
    f.feed(f.make_msg(kChat, kHusband, "two"));
    REQUIRE(f.reported_errors().size() == 1);
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::bus_publish_fail);
    REQUIRE(f.reported_errors().at(0).message.contains("2 receive iterations in a row failed"));
    REQUIRE(logs.line_containing(spdlog::level::critical, "terminal state").contains("bus_publish_fail"));
    REQUIRE(f.published().empty());

    /* Past the limit the loop still serves the root's stop(): a later failure is logged, never reported twice. */
    f.feed(f.make_msg(kChat, kHusband, "three"));
    REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "failure 3/2").empty());
    REQUIRE(f.reported_errors().size() == 1);
}

/* ------ the shutdown order: stop_accepting(), then the two bounded steps of stop() ------ */

/* Inbound traffic ends at stop_accepting() — no event, no read receipt, counted like any other message not
   accepted — while the command path stays open for what the root's drain still delivers. */
TEST_CASE("channel_tg: stop_accepting() ends inbound traffic and keeps the command path", "[channel_tg][lifecycle]") {
    LogCapture logs;
    Fixture f;
    f.load_contacts({kFriend});

    f.channel->stop_accepting();
    REQUIRE_FALSE(logs.line_containing(spdlog::level::info, "quiescing").empty());

    f.feed(f.make_msg(kChat, kFriend, "too late"));
    REQUIRE(f.published().empty());
    REQUIRE(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered});
    REQUIRE_FALSE(logs.line_containing(spdlog::level::info, "dropped — shutting down").empty());
    REQUIRE(f.count_sent(td_api::viewMessages::ID) == 0);

    f.send_x();
    REQUIRE(f.sends_to(kChat) == 1);

    f.channel->stop_accepting();
    REQUIRE_FALSE(logs.line_containing(spdlog::level::warn, "stop_accepting() ignored — channel is quiescing").empty());
}

/* The criterion of the order: a command published just before stop() — the root drains the bus after Brain stops —
   reaches the client before close, and close waits for the send's outcome. The receive loop's steps have no handle
   to wait on, so each step's Info line is what tells the test it has begun. */
TEST_CASE("channel_tg: a command published just before stop() is sent before close, and its outcome is awaited",
          "[channel_tg][lifecycle][send]") {
    LogCapture logs;
    const auto budget = std::chrono::seconds{5};
    Fixture f{husband_config(), no_console(), [](const std::string&) -> int { return 0; }, false, budget};
    f.authorize();

    /* The root's order, with the test standing in for Brain's last handler: the channel stops accepting, the
       handler runs to completion and publishes its command on the way out, the root drains — and only then does
       the channel stop. The command is delivered but not yet answered by TDLib when stop() begins. */
    f.channel->stop_accepting();
    f.bus->publish(SendMessageCommand{
        "0123456789abcdef",
        OutgoingMessage{.chat_id = kChat, .text = "last", .reply_to_message_id = std::nullopt, .attachments = {}}});
    f.bus->drain().wait();
    REQUIRE(f.sends_to(kChat) == 1);

    std::thread stopper([&] { f.channel->stop().wait(); });
    CHECK(logs.wait_for_line(spdlog::level::info, "1 send(s) pending"));
    CHECK(f.count_sent(td_api::close::ID) == 0); /* the send's outcome is what close waits for */

    /* TDLib's provisional answer moves the send to the outcome queue; it is still pending. */
    auto provisional = f.make_msg(kChat, kSelf, "last", true);
    provisional->id_ = -1;
    f.td->respond<td_api::sendMessage>(std::move(provisional));
    CHECK(f.td->wait_idle(kWait));
    CHECK(f.count_sent(td_api::close::ID) == 0);

    /* The outcome arrives: settled, and only now the close. */
    f.td->push_update(
        td_api::make_object<td_api::updateMessageSendSucceeded>(f.make_msg(kChat, kSelf, "last", true), -1));
    stopper.join();

    const auto ids = f.td->sent_function_ids();
    REQUIRE(std::ranges::find(ids, td_api::sendMessage::ID) < std::ranges::find(ids, td_api::close::ID));
    REQUIRE(logs.line_containing("message send succeeded").contains("trace_id=0123456789abcdef"));
    REQUIRE_FALSE(logs.line_containing(spdlog::level::info, "closing TDLib").empty());
    REQUIRE_FALSE(logs.line_containing(spdlog::level::info, "TDLib client destroyed").empty());
    REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::ok});
}

/* A step that runs out of its budget logs at Error and the shutdown goes on; the budget is measured on the
   injected clock, so the test spends it. */
TEST_CASE("channel_tg: a send TDLib never answers is abandoned at the deadline and close is sent anyway",
          "[channel_tg][lifecycle][send][log]") {
    LogCapture logs;
    const auto budget = std::chrono::seconds{3};
    Fixture f{husband_config(), no_console(), [](const std::string&) -> int { return 0; }, false, budget};
    f.authorize();
    f.send_x();

    std::thread stopper([&] { f.channel->stop().wait(); });
    CHECK(logs.wait_for_line(spdlog::level::info, "1 send(s) pending"));
    f.clock->advance(budget);
    stopper.join();

    REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "1 send(s) still without an outcome after 3000ms").empty());
    REQUIRE(f.count_sent(td_api::close::ID) == 1);
    REQUIRE_FALSE(logs.line_containing(spdlog::level::info, "TDLib client destroyed").empty());
}

TEST_CASE("channel_tg: a close TDLib never confirms ends at the deadline", "[channel_tg][lifecycle][log]") {
    LogCapture logs;
    const auto budget = std::chrono::seconds{3};
    Fixture f{husband_config(), no_console(), [](const std::string&) -> int { return 0; }, false, budget};
    f.td->set_auto_close(false);

    std::thread stopper([&] { f.channel->stop().wait(); });
    CHECK(logs.wait_for_line(spdlog::level::info, "closing TDLib"));
    CHECK(f.td->wait_for_function(td_api::close::ID, kWait));
    f.clock->advance(budget);
    stopper.join();

    REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "did not confirm close within 3000ms").empty());
    REQUIRE_FALSE(logs.line_containing(spdlog::level::info, "TDLib client destroyed").empty());
    REQUIRE_FALSE(f.td->wait_idle(std::chrono::milliseconds{100})); /* the loop is gone */
    REQUIRE(f.reported_errors().empty()); /* a voluntary close, even an unconfirmed one, is not an error */
}

namespace {

/* A channel that is never started: the directory is only touched by start(). */
TelegramConfig lifecycle_config(const char* name) {
    TelegramConfig cfg;
    cfg.tdlib_db_path = (std::filesystem::temp_directory_path() / name).string();
    std::filesystem::remove_all(cfg.tdlib_db_path);
    return cfg;
}

} // namespace

TEST_CASE("channel_tg: start() opens the client and kicks off auth; stop() joins the receive loop",
          "[channel_tg][lifecycle]") {
    const auto cfg = lifecycle_config("smlq_channel_tg_lifecycle_test");
    const auto db_path = std::filesystem::path{cfg.tdlib_db_path};
    auto fake = std::make_shared<testing::FakeTdClient>();
    auto channel = testing::make_test_channel(
        std::make_shared<aw::tobus::InProcessBus>(), cfg, std::make_shared<aw::smlq_sfw::core::ITelemetry>(),
        [](const std::string&) -> int { return 0; }, no_console(),
        [fake]() -> std::shared_ptr<ctg::ITdClient> { return fake; });
    /* Scripted before start(): the receive thread picks it up as soon as it spins, exactly like a TDLib update. */
    fake->push_update(td_api::make_object<td_api::updateAuthorizationState>(
        td_api::make_object<td_api::authorizationStateWaitTdlibParameters>()));

    channel->start().wait();

    REQUIRE(std::filesystem::is_directory(db_path));
    REQUIRE(fake->wait_for_function(td_api::setTdlibParameters::ID, kWait));
    /* No proxy configured: start() disables whatever TDLib remembers, then kicks off auth. */
    REQUIRE(fake->sent_function_ids() == std::vector<std::int32_t>{td_api::disableProxy::ID,
                                                                   td_api::getAuthorizationState::ID,
                                                                   td_api::setTdlibParameters::ID});

    channel->stop().wait();

    REQUIRE_FALSE(fake->wait_idle(std::chrono::milliseconds{100})); /* the loop is gone */
    std::filesystem::remove_all(db_path);
}

TEST_CASE("channel_tg: stop() without start() leaves a channel that start() refuses", "[channel_tg][lifecycle]") {
    int clients = 0;
    auto channel = testing::make_test_channel(
        std::make_shared<aw::tobus::InProcessBus>(), lifecycle_config("smlq_channel_tg_never_started_test"),
        std::make_shared<aw::smlq_sfw::core::ITelemetry>(), [](const std::string&) -> int { return 0; }, no_console(),
        [&clients]() -> std::shared_ptr<ctg::ITdClient> {
            ++clients;
            return std::make_shared<testing::FakeTdClient>();
        });

    channel->stop().wait();
    channel->start().wait();

    REQUIRE(clients == 0);
}

TEST_CASE("channel_tg: repeated start() and stop() are no-ops", "[channel_tg][lifecycle]") {
    Fixture f;

    SECTION("second start() keeps the first receive loop") {
        f.channel->start().wait();
        REQUIRE(f.td->sent_function_ids().empty()); /* no second kick */
        REQUIRE(f.td->wait_idle(kWait));            /* the original loop is still receiving */
    }
    SECTION("second stop() leaves the channel stopped") {
        f.channel->stop().wait();
        REQUIRE(f.telemetry->auth() == std::vector<bool>{false}); /* one loop exit, one report */
        f.channel->stop().wait();
        REQUIRE(f.telemetry->auth() == std::vector<bool>{false});
        REQUIRE_FALSE(f.td->wait_idle(std::chrono::milliseconds{100}));
    }
    SECTION("start() after stop() does not reopen the client") {
        f.channel->stop().wait();
        f.channel->start().wait();
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::close::ID});
        REQUIRE_FALSE(f.td->wait_idle(std::chrono::milliseconds{100}));
    }
}

namespace {

/* Holds start() inside the client factory until released, so a test can call stop() while start() is in flight. */
struct StartGate {
    std::mutex m;
    std::condition_variable cv;
    bool entered = false;
    bool open = false;

    /* Runs inside the td_client_fn, i.e. in the middle of start(). */
    void hold() {
        std::unique_lock lock(m);
        entered = true;
        cv.notify_all();
        cv.wait(lock, [this]() { return open; });
    }
    void wait_entered() {
        std::unique_lock lock(m);
        cv.wait(lock, [this]() { return entered; });
    }
    void release() {
        {
            std::scoped_lock lock(m);
            open = true;
        }
        cv.notify_all();
    }
};

} // namespace

TEST_CASE("channel_tg: stop() during start() waits for it and leaves no thread behind", "[channel_tg][lifecycle]") {
    StartGate gate;
    auto fake = std::make_shared<testing::FakeTdClient>();
    auto channel = testing::make_test_channel(
        std::make_shared<aw::tobus::InProcessBus>(), lifecycle_config("smlq_channel_tg_stop_during_start_test"),
        std::make_shared<aw::smlq_sfw::core::ITelemetry>(), [](const std::string&) -> int { return 0; }, no_console(),
        [&gate, fake]() -> std::shared_ptr<ctg::ITdClient> {
            gate.hold();
            return fake;
        });

    std::thread starter([&]() { channel->start().wait(); });
    gate.wait_entered(); /* the lifecycle is `starting` and will stay so until the gate opens */

    std::atomic<bool> stopped{false};
    std::thread stopper([&]() {
        channel->stop().wait();
        stopped = true;
    });
    /* Negative check, so the sleep cannot cause a false failure: while start() is held, stop() has no way back. */
    std::this_thread::sleep_for(std::chrono::milliseconds{100});
    REQUIRE_FALSE(stopped.load());
    gate.release();
    starter.join();
    stopper.join();

    REQUIRE(stopped);
    REQUIRE(fake->sent_function_ids() ==
            std::vector<std::int32_t>{td_api::disableProxy::ID, td_api::getAuthorizationState::ID, td_api::close::ID});
    REQUIRE_FALSE(fake->wait_idle(std::chrono::milliseconds{100})); /* the receive loop is gone */
}

TEST_CASE("channel_tg: a failed start() leaves a channel that stop() closes without hanging",
          "[channel_tg][lifecycle]") {
    auto channel = testing::make_test_channel(
        std::make_shared<aw::tobus::InProcessBus>(), lifecycle_config("smlq_channel_tg_failed_start_test"),
        std::make_shared<aw::smlq_sfw::core::ITelemetry>(), [](const std::string&) -> int { return 0; }, no_console(),
        []() -> std::shared_ptr<ctg::ITdClient> { throw std::runtime_error("tdlib unavailable"); });

    REQUIRE_THROWS_AS(channel->start().wait(), std::runtime_error);
    /* The timeout turns a lifecycle deadlock into a failure instead of a hung suite. */
    auto stopped = std::async(std::launch::async, [&]() { channel->stop().wait(); });
    REQUIRE(stopped.wait_for(kWait) == std::future_status::ready);
}

/* A blocked network: TDLib reuses the authorised session from disk and reports `connecting` forever. The channel
   must turn that into a terminal, actionable failure — the operator action in the message — instead of a bot that
   looks alive and never answers, but only after giving a blip a chance to pass. The deadline reads the injected
   clock, so the tests advance it rather than sleeping. */
namespace {

/* One connect window passes with the socket still `connecting`: advance past the window and let the loop notice. */
void spend_a_window(Fixture& f, std::chrono::seconds window) {
    f.clock->advance(window);
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateConnecting>()));
    f.settle();
}

} // namespace

TEST_CASE("channel_tg: a socket that never reaches ready spends every window, then fails terminally",
          "[channel_tg][terminal][connection]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    config.connect_attempts = 3;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateConnecting>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    /* Not connected: the gauge that the container health check reads is 0 even though authorized is 1. */
    REQUIRE(f.telemetry->connection().back() == ConnectionState::connecting);

    /* One tick short of the first window: nothing fires. */
    f.clock->advance(std::chrono::seconds(4));
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateConnecting>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());

    /* Windows 1 and 2 expire: a blip gets more chances, nothing is terminal yet. */
    spend_a_window(f, std::chrono::seconds(2));
    REQUIRE(f.reported_errors().empty());
    spend_a_window(f, std::chrono::seconds(5));
    REQUIRE(f.reported_errors().empty());

    /* The third expiry is the last window: terminal, exactly once, naming the network, the remedy and the count. */
    spend_a_window(f, std::chrono::seconds(5));
    REQUIRE(f.wait_for_errors(1));
    f.settle();
    REQUIRE(f.reported_errors().size() == 1);
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_connection_fail);
    REQUIRE(f.reported_errors().at(0).message.contains("unreachable"));
    REQUIRE(f.reported_errors().at(0).message.contains("VPN"));
    REQUIRE(f.reported_errors().at(0).message.contains("3 attempts"));
    f.channel->stop().wait();
}

TEST_CASE("channel_tg: reaching ready reports connected and cancels the connect deadline", "[channel_tg][connection]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    REQUIRE(f.telemetry->connection().back() == ConnectionState::ready);

    /* Long past the deadline: it was cancelled by `ready`, so still nothing. */
    f.clock->advance(std::chrono::seconds(60));
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    f.channel->stop().wait();
}

TEST_CASE("channel_tg: a socket that drops after ready gets the full budget again",
          "[channel_tg][terminal][connection]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    config.connect_attempts = 2;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());

    /* Spend one window while `connecting`, then recover: the count resets on ready. */
    spend_a_window(f, std::chrono::seconds(6));
    REQUIRE(f.reported_errors().empty());
    f.clock->advance(std::chrono::seconds(30));
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());

    /* The drop re-arms from now, not from start-up, with a fresh budget: 4 s in, nothing. */
    f.clock->advance(std::chrono::seconds(30));
    f.td->push_update(td_api::make_object<td_api::updateConnectionState>(
        td_api::make_object<td_api::connectionStateWaitingForNetwork>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    REQUIRE(f.telemetry->connection().back() == ConnectionState::waiting);

    /* Two full windows after the drop — the budget was reset, so the first one is survived. */
    spend_a_window(f, std::chrono::seconds(6));
    REQUIRE(f.reported_errors().empty());
    spend_a_window(f, std::chrono::seconds(5));
    REQUIRE(f.wait_for_errors(1));
    f.settle();
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_connection_fail);
    f.channel->stop().wait();
}

/* A healthy connection flips ready -> updating -> ready constantly (updating = connected, downloading the delta).
   Both are established: the gauge must stay 1 and the deadline must never arm, or every flip would make the
   container health check flicker and re-open the connect window. */
TEST_CASE("channel_tg: updating counts as connected and never re-arms the deadline", "[channel_tg][connection]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();

    for (int i = 0; i < 3; ++i) {
        f.clock->advance(std::chrono::seconds(4));
        f.td->push_update(
            td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateUpdating>()));
        f.settle();
        REQUIRE(f.telemetry->connection().back() == ConnectionState::ready);

        f.clock->advance(std::chrono::seconds(4));
        f.td->push_update(
            td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
        f.settle();
        REQUIRE(f.telemetry->connection().back() == ConnectionState::ready);
    }
    /* 24 s of flipping on a 5 s window: a re-arm on any flip would have fired by now. */
    REQUIRE(f.reported_errors().empty());
    f.channel->stop().wait();
}

/* Where Telegram is blocked, telegram.proxy carries a share link and TDLib routes through it. The link is the single
   source of truth: TDLib remembers the enabled proxy in its session directory, so a channel started without one must
   disable what an earlier link left behind. The secret never reaches the log in either case. */
constexpr const char* kProxyLink = "tg://proxy?server=127.0.0.1&port=1042&secret=dd00112233445566778899aabbccddeeff";

TEST_CASE("channel_tg: a configured proxy is added and enabled before auth starts", "[channel_tg][proxy]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.proxy = kProxyLink;
    Fixture f{config, no_console(), [](const std::string&) -> int { return 0; }, /*keep_start_traffic=*/true};
    REQUIRE(f.td->sent_function_ids() ==
            std::vector<std::int32_t>{td_api::addProxy::ID, td_api::getAuthorizationState::ID});
    bool checked = false;
    checked = f.td->with_request<td_api::addProxy>([](const td_api::addProxy& request) {
        REQUIRE(request.enable_);
        REQUIRE(request.proxy_->server_ == "127.0.0.1");
        REQUIRE(request.proxy_->port_ == 1042);
        REQUIRE(request.proxy_->type_->get_id() == td_api::proxyTypeMtproto::ID);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto& type = static_cast<const td_api::proxyTypeMtproto&>(*request.proxy_->type_);
        REQUIRE(type.secret_ == "dd00112233445566778899aabbccddeeff");
        return true;
    });
    REQUIRE(checked);

    /* TDLib's answer confirms the route by proxy id; the log names the proxy, never its secret. */
    f.td->respond<td_api::addProxy>(td_api::make_object<td_api::addedProxy>(7, 0, true, "", nullptr));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    REQUIRE_FALSE(log.line_containing("proxy enabled by TDLib id=7").empty());
    REQUIRE(log.line_containing("proxy enabled").contains("127.0.0.1:1042 (mtproto)"));
    for (const auto& line : log.lines())
        REQUIRE_FALSE(line.contains("dd00112233"));
}

TEST_CASE("channel_tg: without a proxy the channel disables whatever TDLib remembers", "[channel_tg][proxy]") {
    Fixture f{husband_config(), no_console(), [](const std::string&) -> int { return 0; }, /*keep_start_traffic=*/true};
    REQUIRE(f.td->sent_function_ids() ==
            std::vector<std::int32_t>{td_api::disableProxy::ID, td_api::getAuthorizationState::ID});
    f.td->respond<td_api::disableProxy>(td_api::make_object<td_api::ok>());
    f.settle();
    REQUIRE(f.reported_errors().empty());
}

TEST_CASE("channel_tg: a proxy TDLib rejects is terminal config_invalid and its secret is never logged",
          "[channel_tg][proxy][terminal]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.proxy = "tg://proxy?server=127.0.0.1&port=1042&secret=topsecret";
    Fixture f{config, no_console(), [](const std::string&) -> int { return 0; }, /*keep_start_traffic=*/true};
    f.td->respond<td_api::addProxy>(td_api::make_object<td_api::error>(400, "Wrong proxy secret"));
    REQUIRE(f.wait_for_errors(1));
    f.settle();
    REQUIRE(f.reported_errors().size() == 1);
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::config_invalid);
    REQUIRE(f.reported_errors().at(0).message.contains("telegram.proxy"));
    REQUIRE(f.reported_errors().at(0).message.contains("Wrong proxy secret"));
    REQUIRE(f.telemetry->auth().back() == false);
    f.channel->stop().wait();
    REQUIRE_FALSE(log.line_containing("addProxy rejected").empty());
    for (const auto& line : log.lines())
        REQUIRE_FALSE(line.contains("topsecret"));
}

TEST_CASE("channel_tg: a socket that never reaches ready behind a proxy blames the proxy, not a missing VPN",
          "[channel_tg][proxy][terminal]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    config.connect_attempts = 1;
    config.proxy = "tg://socks?server=10.0.0.1&port=1080";
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    spend_a_window(f, std::chrono::seconds(5));
    REQUIRE(f.wait_for_errors(1));
    f.settle();
    const auto message = f.reported_errors().at(0).message;
    REQUIRE(message.contains("10.0.0.1:1080 (socks5)"));
    REQUIRE_FALSE(message.contains("VPN"));
    f.channel->stop().wait();
}

} // namespace
