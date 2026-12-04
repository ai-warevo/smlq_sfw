#include "channel_tg/tg_channel.hpp"
#include "channel_tg/testing.hpp"
#include "core/channel/events.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <thread>
#include <vector>

namespace td_api = td::td_api;
namespace ctg = aw::smlq_sfw::channel_tg;
namespace testing = aw::smlq_sfw::channel_tg::testing;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::channel::MessageReceivedEvent;

namespace {

/* Same behaviour as make_test_channel's default: a prompt reached by accident fails closed. */
ctg::auth_input_fn no_console() {
    return [](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> { return std::nullopt; };
}

constexpr std::int64_t kSelf = 1;
constexpr std::int64_t kHusband = 50;
constexpr std::int64_t kFriend = 60;
constexpr std::int64_t kChat = 500;

struct RecordingTelemetry final : aw::smlq_sfw::core::ITelemetry {
    std::vector<bool> auth;
    std::vector<aw::smlq_sfw::core::ReceiveStatus> received;
    std::vector<aw::smlq_sfw::core::SendStatus> sent;
    void set_authorized(bool value) override { auth.push_back(value); }
    void message_received(aw::smlq_sfw::core::ReceiveStatus s) override { received.push_back(s); }
    void message_sent(aw::smlq_sfw::core::SendStatus s) override { sent.push_back(s); }
};

using aw::smlq_sfw::core::ReceiveStatus;
using aw::smlq_sfw::core::SendStatus;

struct Fixture {
    std::shared_ptr<RecordingTelemetry> telemetry = std::make_shared<RecordingTelemetry>();
    std::shared_ptr<aw::tobus::InProcessBus> bus = std::make_shared<aw::tobus::InProcessBus>();
    std::shared_ptr<testing::FakeTdClient> td = std::make_shared<testing::FakeTdClient>();
    TelegramConfig cfg;
    testing::TestChannel tc;
    std::vector<MessageReceivedEvent> got;
    std::optional<aw::tobus::Subscription> sub;
    std::int64_t next_id = 1000;

    explicit Fixture(TelegramConfig config = TelegramConfig{})
        : cfg(std::move(config)) {
        cfg.husband_user_id = kHusband;
        tc = testing::make_test_channel(
            bus, cfg, telemetry, [](const std::string&) -> int { return 0; }, no_console(),
            [td = td]() -> std::shared_ptr<ctg::ITdClient> { return td; });
        /* The fake client is open but no thread runs: hooks drive the dispatcher synchronously. */
        tc.hooks->open_client();
        /* Backlog filter compares against startup; push it into the past so "now" messages pass. */
        tc.hooks->set_startup_time(std::chrono::system_clock::now() - std::chrono::hours(1));
        sub = bus->subscribe<MessageReceivedEvent>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
            [this](MessageReceivedEvent evt) -> aw::tpl::threading::tasks::Task<void> {
                got.push_back(std::move(evt));
                co_return;
            });
    }

    td_api::object_ptr<td_api::message> make_msg(std::int64_t chat, std::int64_t sender, const std::string& text,
                                                 bool outgoing = false) {
        auto m = td_api::make_object<td_api::message>();
        m->id_ = next_id++;
        m->chat_id_ = chat;
        m->is_outgoing_ = outgoing;
        m->date_ = static_cast<std::int32_t>(std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()));
        m->sender_id_ = td_api::make_object<td_api::messageSenderUser>(sender);
        auto content = td_api::make_object<td_api::messageText>();
        content->text_ = td_api::make_object<td_api::formattedText>();
        content->text_->text_ = text;
        m->content_ = std::move(content);
        return m;
    }

    void feed(td_api::object_ptr<td_api::message> m) const {
        tc.hooks->handle_update(td_api::make_object<td_api::updateNewMessage>(std::move(m)));
        bus->drain().wait();
    }

    void load_contacts(std::vector<std::int64_t> ids) const {
        tc.hooks->handle_response(
            2, td_api::make_object<td_api::users>(static_cast<std::int32_t>(ids.size()), std::move(ids)));
    }
};

} // namespace

TEST_CASE("channel_tg: trace id generator yields 16 lowercase hex chars", "[channel_tg][trace]") {
    for (int i = 0; i < 20; ++i) {
        const auto id = testing::make_trace_id_for_test();
        REQUIRE(id.size() == 16);
        REQUIRE(std::ranges::all_of(id, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }));
    }
}

TEST_CASE("channel_tg: factory builds a channel", "[channel_tg]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    TelegramConfig cfg;
    REQUIRE(aw::smlq_sfw::channel_tg::create_channel(bus, cfg) != nullptr);
}

TEST_CASE("channel_tg: accept filter", "[channel_tg][filter]") {
    Fixture f;
    f.tc.hooks->set_self_user_id(kSelf);

    SECTION("stranger rejected before contacts load") {
        REQUIRE_FALSE(f.tc.hooks->accept(*f.make_msg(kChat, kFriend, "hi")));
    }
    SECTION("husband accepted before contacts load") {
        REQUIRE(f.tc.hooks->accept(*f.make_msg(kChat, kHusband, "hi")));
    }
    SECTION("stranger rejected after a getContacts error") {
        f.tc.hooks->handle_response(2, td_api::make_object<td_api::error>(500, "network"));
        REQUIRE_FALSE(f.tc.hooks->accept(*f.make_msg(kChat, kFriend, "hi")));
        REQUIRE(f.tc.hooks->accept(*f.make_msg(kChat, kHusband, "hi")));
    }
    SECTION("husband id 0 with empty contacts rejects everyone") {
        TelegramConfig c;
        auto tc = testing::make_test_channel(f.bus, c);
        tc.hooks->set_startup_time(std::chrono::system_clock::now() - std::chrono::hours(1));
        REQUIRE_FALSE(tc.hooks->accept(*f.make_msg(kChat, 0, "hi")));
        REQUIRE_FALSE(tc.hooks->accept(*f.make_msg(kChat, kFriend, "hi")));
    }
    SECTION("outgoing dropped") {
        REQUIRE_FALSE(f.tc.hooks->accept(*f.make_msg(kChat, kFriend, "hi", true)));
    }
    SECTION("self-sent dropped") {
        REQUIRE_FALSE(f.tc.hooks->accept(*f.make_msg(kChat, kSelf, "hi")));
    }
    SECTION("group / channel chat dropped") {
        REQUIRE_FALSE(f.tc.hooks->accept(*f.make_msg(-100, kFriend, "hi")));
        REQUIRE_FALSE(f.tc.hooks->accept(*f.make_msg(0, kFriend, "hi")));
    }
    SECTION("non-contact dropped once contacts are loaded") {
        f.load_contacts({kFriend});
        REQUIRE(f.tc.hooks->accept(*f.make_msg(kChat, kFriend, "hi")));
        REQUIRE(f.tc.hooks->accept(*f.make_msg(kChat, kHusband, "hi")));
        REQUIRE_FALSE(f.tc.hooks->accept(*f.make_msg(kChat, 999, "hi")));
    }
    SECTION("non-text content dropped") {
        f.load_contacts({kFriend});
        auto m = f.make_msg(kChat, kFriend, "x");
        m->content_ = td_api::make_object<td_api::messageContactRegistered>();
        REQUIRE_FALSE(f.tc.hooks->accept(*m));
        m->content_ = nullptr;
        REQUIRE_FALSE(f.tc.hooks->accept(*m));
    }
    SECTION("backlog older than startup dropped") {
        f.load_contacts({kFriend});
        auto m = f.make_msg(kChat, kFriend, "old");
        m->date_ = static_cast<std::int32_t>(
            std::chrono::system_clock::to_time_t(std::chrono::system_clock::now() - std::chrono::hours(3)));
        REQUIRE_FALSE(f.tc.hooks->accept(*m));
    }
    SECTION("duplicates dropped") {
        f.load_contacts({kFriend});
        auto m = f.make_msg(kChat, kFriend, "dup");
        REQUIRE(f.tc.hooks->accept(*m));
        REQUIRE_FALSE(f.tc.hooks->accept(*m));
    }
    SECTION("dedup cache stays bounded and still accepts fresh ids") {
        f.load_contacts({kFriend});
        for (int i = 0; i < 300; ++i) {
            REQUIRE(f.tc.hooks->accept(*f.make_msg(kChat, kFriend, "n")));
        }
    }
    SECTION("non-user sender is rejected") {
        f.load_contacts({kFriend});
        auto m = f.make_msg(kChat, kFriend, "x");
        m->sender_id_ = td_api::make_object<td_api::messageSenderChat>(kChat);
        REQUIRE_FALSE(f.tc.hooks->accept(*m));
    }
}

TEST_CASE("channel_tg: updateNewMessage publishes MessageReceivedEvent", "[channel_tg][dispatch]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed(f.make_msg(kChat, kFriend, "hello"));

    REQUIRE(f.got.size() == 1);
    REQUIRE(f.got.at(0).message.text == "hello");
    REQUIRE(f.got.at(0).message.chat_id == kChat);
    REQUIRE(f.got.at(0).message.sender_user_id == kFriend);
    REQUIRE(f.got.at(0).message.is_private_chat);
    REQUIRE(f.got.at(0).trace_id.size() == 16);
}

TEST_CASE("channel_tg: rejected / empty messages are not published", "[channel_tg][dispatch]") {
    Fixture f;
    f.feed(f.make_msg(kChat, kFriend, "", false));
    f.feed(f.make_msg(-5, kFriend, "group"));
    f.feed(f.make_msg(kChat, kFriend, "mine", true));
    REQUIRE(f.got.empty());
}

TEST_CASE("channel_tg: updateNewMessage with null message is ignored", "[channel_tg][dispatch]") {
    Fixture f;
    f.tc.hooks->handle_update(td_api::make_object<td_api::updateNewMessage>(nullptr));
    f.tc.hooks->handle_update(nullptr);
    REQUIRE(f.got.empty());
}

TEST_CASE("channel_tg: unrelated updates are tolerated", "[channel_tg][dispatch]") {
    Fixture f;
    f.tc.hooks->handle_update(td_api::make_object<td_api::updateOption>("x", nullptr));
    f.tc.hooks->handle_update(
        td_api::make_object<td_api::updateAnimationSearchParameters>("p", std::vector<std::string>{}));
    f.tc.hooks->handle_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    REQUIRE(f.got.empty());
}

TEST_CASE("channel_tg: query responses", "[channel_tg][response]") {
    Fixture f;

    SECTION("null result ignored") {
        f.tc.hooks->handle_response(1, nullptr);
        REQUIRE(f.tc.hooks->self_user_id() == 0);
    }
    SECTION("getMe stores own id") {
        auto u = td_api::make_object<td_api::user>();
        u->id_ = 777;
        f.tc.hooks->handle_response(1, std::move(u));
        REQUIRE(f.tc.hooks->self_user_id() == 777);
    }
    SECTION("contacts always include husband") {
        f.load_contacts({1, 2, 3});
        REQUIRE(f.tc.hooks->contact_count() == 4);
    }
    SECTION("husband id 0 is not added") {
        TelegramConfig c;
        auto tc = testing::make_test_channel(f.bus, c);
        tc.hooks->handle_response(2, td_api::make_object<td_api::users>(1, std::vector<std::int64_t>{9}));
        REQUIRE(tc.hooks->contact_count() == 1);
    }
    SECTION("error result is logged, not thrown") {
        f.tc.hooks->handle_response(3, td_api::make_object<td_api::error>(400, "bad"));
        SUCCEED();
    }
    SECTION("unknown result type ignored") {
        f.tc.hooks->handle_response(4, td_api::make_object<td_api::ok>());
        SUCCEED();
    }
}

TEST_CASE("channel_tg: authorization state transitions", "[channel_tg][auth]") {
    TelegramConfig configured;
    configured.api_id = 94575;
    configured.api_hash = "abcdef0123456789abcdef0123456789";
    Fixture f{configured};
    auto auth = [&](td_api::object_ptr<td_api::AuthorizationState> s) {
        f.tc.hooks->handle_update(td_api::make_object<td_api::updateAuthorizationState>(std::move(s)));
    };
    auto no_requests = [&] { return f.td->sent_function_ids().empty(); };

    /* Every state is driven through the real dispatcher; the fake client records exactly what TDLib would get. */
    SECTION("wait parameters sends setTdlibParameters with the configured credentials") {
        auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::setTdlibParameters::ID});
        REQUIRE(f.td->with_request<td_api::setTdlibParameters>([&](const td_api::setTdlibParameters& p) {
            return p.api_id_ == 94575 && p.api_hash_ == "abcdef0123456789abcdef0123456789" &&
                   p.database_directory_ == configured.tdlib_db_path && p.use_message_database_ && !p.use_test_dc_;
        }));
    }
    SECTION("wait phone number asks for a QR code, nothing else") {
        auth(td_api::make_object<td_api::authorizationStateWaitPhoneNumber>());
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::requestQrCodeAuthentication::ID});
    }
    SECTION("ready marks channel authorized and fetches own id and contacts") {
        auth(td_api::make_object<td_api::authorizationStateReady>());
        REQUIRE(f.tc.hooks->authorized());
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::getMe::ID, td_api::getContacts::ID});
    }
    SECTION("closing / logging out / closed send nothing") {
        auth(td_api::make_object<td_api::authorizationStateClosing>());
        auth(td_api::make_object<td_api::authorizationStateLoggingOut>());
        auth(td_api::make_object<td_api::authorizationStateClosed>());
        REQUIRE(no_requests());
        REQUIRE_FALSE(f.tc.hooks->authorized());
        REQUIRE_FALSE(f.tc.hooks->running());
    }
    SECTION("unhandled state") {
        auth(td_api::make_object<td_api::authorizationStateWaitEmailAddress>(false, false));
        REQUIRE(no_requests());
    }
    SECTION("null state ignored") {
        auth(nullptr);
        REQUIRE(no_requests());
    }
}

/* The QR link is network input on its way into another program's argument vector. The fake renderer counts calls:
   a well-formed link reaches it exactly once, every other link must be stopped before it. */
TEST_CASE("channel_tg: QR login link is validated before it reaches the renderer", "[channel_tg][auth][qr]") {
    int renderer_calls = 0;
    int renderer_rc = 0;
    std::string rendered_link;
    auto tc =
        testing::make_test_channel(std::make_shared<aw::tobus::InProcessBus>(), TelegramConfig{},
                                   std::make_shared<aw::smlq_sfw::core::ITelemetry>(), [&](const std::string& link) {
                                       ++renderer_calls;
                                       rendered_link = link;
                                       return renderer_rc;
                                   });
    auto auth = [&](const std::string& link) {
        tc.hooks->handle_update(td_api::make_object<td_api::updateAuthorizationState>(
            td_api::make_object<td_api::authorizationStateWaitOtherDeviceConfirmation>(link)));
    };

    SECTION("well-formed link is handed to the renderer verbatim, once") {
        auth("tg://login?token=abcDEF012_-xyz");
        REQUIRE(renderer_calls == 1);
        REQUIRE(rendered_link == "tg://login?token=abcDEF012_-xyz");
    }

    SECTION("renderer failure is reported, not fatal") {
        renderer_rc = 1;
        auth("tg://login?token=abc");
        REQUIRE(renderer_calls == 1);
    }

    /* Each payload is dangerous only inside a shell; the renderer must never see any of them. */
    SECTION("malformed and shell-injection links are rejected before the renderer") {
        std::filesystem::remove("/tmp/smlq_pwn"); /* a leftover from a manual repro must not fail the suite */
        for (const char* link : {
                 "tg://login?token=$(touch /tmp/smlq_pwn)",     /* command substitution */
                 "tg://login?token=x\";touch /tmp/smlq_pwn;\"", /* quote breakout */
                 "tg://login?token=`touch /tmp/smlq_pwn`",      /* backtick substitution */
                 "tg://login?token=",                           /* empty token */
                 "tg://login?token=abc def",                    /* whitespace */
                 "tg://login?token=abc\nrm -rf /",              /* newline */
                 "tg://login?token=abc&user=x",                 /* extra query parameter */
                 "tg://login?token=abc/../..",                  /* path syntax */
                 "https://login?token=abc",                     /* wrong scheme */
                 "tg://login/?token=abc",                       /* wrong authority */
             }) {
            auth(link);
            INFO("link under test: " << link);
            CHECK(renderer_calls == 0);
        }
        REQUIRE(!std::filesystem::exists("/tmp/smlq_pwn"));
    }
}

TEST_CASE("channel_tg: send paths are no-ops while unauthorized", "[channel_tg][send]") {
    Fixture f;
    REQUIRE_FALSE(f.tc.hooks->authorized());

    aw::smlq_sfw::core::channel::OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "x";
    f.tc.channel->send(m, "0123456789abcdef").wait();
    f.tc.channel->send_typing(kChat, "0123456789abcdef").wait();
    REQUIRE(f.td->sent_function_ids().empty());
    REQUIRE(f.telemetry->sent == std::vector<SendStatus>{SendStatus::dropped});
}

/* The outbound half of the adapter acts on a real account: chat, text and reply target are asserted exactly. */
TEST_CASE("channel_tg: send builds sendMessage with chat and text, no reply", "[channel_tg][send]") {
    Fixture f;
    f.tc.hooks->set_authorized(true);

    aw::smlq_sfw::core::channel::OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "plain";
    f.tc.channel->send(m, "0123456789abcdef").wait();

    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::sendMessage::ID});
    REQUIRE(f.td->with_request<td_api::sendMessage>([&](const td_api::sendMessage& s) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
        const auto& text = static_cast<const td_api::inputMessageText&>(*s.input_message_content_);
        return s.chat_id_ == kChat && text.text_->text_ == "plain" && s.reply_to_ == nullptr;
    }));
}

TEST_CASE("channel_tg: send with reply_to_message_id targets that message", "[channel_tg][send]") {
    Fixture f;
    f.tc.hooks->set_authorized(true);

    aw::smlq_sfw::core::channel::OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "answer";
    m.reply_to_message_id = 9;
    f.tc.channel->send(m, "0123456789abcdef").wait();

    REQUIRE(f.td->with_request<td_api::sendMessage>([&](const td_api::sendMessage& s) {
        if (!s.reply_to_ || s.reply_to_->get_id() != td_api::inputMessageReplyToMessage::ID) return false;
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast)
        return static_cast<const td_api::inputMessageReplyToMessage&>(*s.reply_to_).message_id_ == 9;
    }));
}

TEST_CASE("channel_tg: send_typing sends a typing action to the chat", "[channel_tg][send]") {
    Fixture f;
    f.tc.hooks->set_authorized(true);

    f.tc.channel->send_typing(kChat, "0123456789abcdef").wait();

    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::sendChatAction::ID});
    REQUIRE(f.td->with_request<td_api::sendChatAction>([&](const td_api::sendChatAction& a) {
        return a.chat_id_ == kChat && a.action_ && a.action_->get_id() == td_api::chatActionTyping::ID;
    }));
}

TEST_CASE("channel_tg: an accepted message is marked read with viewMessages", "[channel_tg][dispatch]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed(f.make_msg(kChat, kFriend, "hello"));

    REQUIRE(f.got.size() == 1);
    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::viewMessages::ID});
    REQUIRE(f.td->with_request<td_api::viewMessages>([&](const td_api::viewMessages& v) {
        return v.chat_id_ == kChat && v.message_ids_ == std::vector<std::int64_t>{f.got.at(0).message.message_id} &&
               v.force_read_;
    }));
}

TEST_CASE("channel_tg: a request before the client exists is dropped, not fatal", "[channel_tg][lifecycle]") {
    /* No open_client(): every send path must survive a channel that was never started. */
    auto tc = testing::make_test_channel(std::make_shared<aw::tobus::InProcessBus>(), TelegramConfig{});
    tc.hooks->handle_update(td_api::make_object<td_api::updateAuthorizationState>(
        td_api::make_object<td_api::authorizationStateWaitPhoneNumber>()));
    tc.hooks->set_authorized(true);
    aw::smlq_sfw::core::channel::OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "x";
    tc.channel->send(m, "0123456789abcdef").wait();
    SUCCEED();
}

TEST_CASE("channel_tg: stop without start is safe", "[channel_tg][lifecycle]") {
    Fixture f;
    f.tc.channel->stop().wait();
    REQUIRE_FALSE(f.tc.hooks->running());
}

namespace {

/* Fixture with a controllable steady clock so refill is tested without sleeping. */
struct RateFixture : Fixture {
    std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();

    RateFixture() {
        tc.hooks->set_clock([this] { return t; });
        load_contacts({kFriend});
    }

    void advance(std::chrono::milliseconds d) { t += d; }

    void send_n(std::int64_t sender, int n) {
        for (int i = 0; i < n; ++i)
            feed(make_msg(kChat, sender, "x"));
    }
};

} // namespace

TEST_CASE("channel_tg: contact burst is throttled", "[channel_tg][ratelimit]") {
    RateFixture f;
    f.send_n(kFriend, 10);
    REQUIRE(f.got.size() == 3); /* default contact burst */
}

TEST_CASE("channel_tg: contact quota refills over time", "[channel_tg][ratelimit]") {
    RateFixture f;
    f.send_n(kFriend, 5);
    REQUIRE(f.got.size() == 3);

    f.advance(std::chrono::milliseconds(2900)); /* just under one 3s refill period */
    f.send_n(kFriend, 1);
    REQUIRE(f.got.size() == 3);

    f.advance(std::chrono::milliseconds(200));
    f.send_n(kFriend, 1);
    REQUIRE(f.got.size() == 4);
}

TEST_CASE("channel_tg: husband gets a high quota but is still bounded", "[channel_tg][ratelimit]") {
    RateFixture f;
    f.send_n(kHusband, 20);
    REQUIRE(f.got.size() == 20);
    f.send_n(kHusband, 5); /* beyond burst: loop protection */
    REQUIRE(f.got.size() == 20);
}

TEST_CASE("channel_tg: sender buckets are independent", "[channel_tg][ratelimit]") {
    RateFixture f;
    f.send_n(kFriend, 10);
    f.send_n(kHusband, 5);
    REQUIRE(f.got.size() == 8);
    REQUIRE(std::ranges::count(f.got, kHusband,
                               [](const MessageReceivedEvent& e) { return e.message.sender_user_id; }) == 5);
}

TEST_CASE("channel_tg: throttled messages emit no read receipt", "[channel_tg][ratelimit]") {
    RateFixture f;
    /* Drain the global outbound bucket so every viewMessages attempt would be counted as a drop. */
    while (f.tc.hooks->outbound_allowed()) {
    }
    const auto base = f.tc.hooks->dropped_outbound();

    f.send_n(kFriend, 3); /* accepted: each attempts one viewMessages -> counted as outbound drops */
    REQUIRE(f.tc.hooks->dropped_outbound() == base + 3);

    f.send_n(kFriend, 5); /* throttled: must not even reach send_request */
    REQUIRE(f.tc.hooks->dropped_outbound() == base + 3);
    REQUIRE(f.got.size() == 3);
}

TEST_CASE("channel_tg: global outbound ceiling and 429 cooldown", "[channel_tg][ratelimit]") {
    RateFixture f;

    SECTION("ceiling blocks after burst and refills") {
        int allowed = 0;
        for (int i = 0; i < 100; ++i)
            allowed += f.tc.hooks->outbound_allowed() ? 1 : 0;
        REQUIRE(allowed == 20);
        f.advance(std::chrono::seconds(1));
        REQUIRE(f.tc.hooks->outbound_allowed());
    }
    SECTION("429 retry-after pauses outbound until it elapses") {
        f.tc.hooks->handle_response(9, td_api::make_object<td_api::error>(429, "Too Many Requests: retry after 5"));
        REQUIRE_FALSE(f.tc.hooks->outbound_allowed());
        f.advance(std::chrono::seconds(4));
        REQUIRE_FALSE(f.tc.hooks->outbound_allowed());
        f.advance(std::chrono::seconds(2));
        REQUIRE(f.tc.hooks->outbound_allowed());
    }
    SECTION("429 without a number falls back to a default cooldown") {
        f.tc.hooks->handle_response(9, td_api::make_object<td_api::error>(429, "Too Many Requests"));
        f.advance(std::chrono::seconds(10));
        REQUIRE_FALSE(f.tc.hooks->outbound_allowed());
        f.advance(std::chrono::seconds(25));
        REQUIRE(f.tc.hooks->outbound_allowed());
    }
}

TEST_CASE("channel_tg: auth state is reported to telemetry", "[channel_tg][telemetry]") {
    Fixture f;
    auto auth = [&](td_api::object_ptr<td_api::AuthorizationState> s) {
        f.tc.hooks->handle_update(td_api::make_object<td_api::updateAuthorizationState>(std::move(s)));
    };
    auth(td_api::make_object<td_api::authorizationStateReady>());
    auth(td_api::make_object<td_api::authorizationStateLoggingOut>());
    auth(td_api::make_object<td_api::authorizationStateReady>());
    auth(td_api::make_object<td_api::authorizationStateClosed>());
    REQUIRE(f.telemetry->auth == std::vector<bool>{true, false, true, false});
}

TEST_CASE("channel_tg: inbound messages are counted accepted or filtered", "[channel_tg][telemetry]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed(f.make_msg(kChat, kFriend, "hello"));      /* accepted */
    f.feed(f.make_msg(kChat, 999, "stranger"));       /* allowlist */
    f.feed(f.make_msg(kChat, kFriend, ""));           /* empty text */
    f.feed(f.make_msg(kChat, kFriend, "mine", true)); /* own echo: not inbound traffic */
    REQUIRE(f.telemetry->received ==
            std::vector<ReceiveStatus>{ReceiveStatus::accepted, ReceiveStatus::filtered, ReceiveStatus::filtered});
}

TEST_CASE("channel_tg: send outcomes are counted", "[channel_tg][telemetry]") {
    Fixture f;
    aw::smlq_sfw::core::channel::OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "x";

    f.tc.channel->send(m, "0123456789abcdef").wait(); /* not authorized */
    f.tc.hooks->handle_update(td_api::make_object<td_api::updateMessageSendSucceeded>(nullptr, 1));
    f.tc.hooks->handle_update(td_api::make_object<td_api::updateMessageSendFailed>(
        nullptr, 2, td_api::make_object<td_api::error>(400, "bad")));
    REQUIRE(f.telemetry->sent == std::vector<SendStatus>{SendStatus::dropped, SendStatus::ok, SendStatus::error});
}

namespace {

struct TerminalFixture : Fixture {
    std::vector<aw::smlq_sfw::core::channel::ChannelErrorEvent> errors;
    std::optional<aw::tobus::Subscription> error_sub;

    TerminalFixture() {
        error_sub = bus->subscribe<aw::smlq_sfw::core::channel::ChannelErrorEvent>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
            [this](aw::smlq_sfw::core::channel::ChannelErrorEvent evt) -> aw::tpl::threading::tasks::Task<void> {
                errors.push_back(std::move(evt));
                co_return;
            });
    }

    void auth(td_api::object_ptr<td_api::AuthorizationState> state) const {
        tc.hooks->handle_update(td_api::make_object<td_api::updateAuthorizationState>(std::move(state)));
        bus->drain().wait();
    }
};

} // namespace

TEST_CASE("channel_tg: logout publishes a terminal ChannelErrorEvent once", "[channel_tg][terminal]") {
    using aw::smlq_sfw::core::ErrorCode;
    TerminalFixture f;
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    REQUIRE(f.errors.empty());

    f.auth(td_api::make_object<td_api::authorizationStateLoggingOut>());
    REQUIRE(f.errors.size() == 1);
    REQUIRE(f.errors.at(0).code == ErrorCode::channel_auth_fail);

    /* TDLib follows a logout with Closed; the root cause was already reported. */
    f.auth(td_api::make_object<td_api::authorizationStateClosed>());
    REQUIRE(f.errors.size() == 1);
}

TEST_CASE("channel_tg: unexpected Closed publishes channel_connection_fail", "[channel_tg][terminal]") {
    TerminalFixture f;
    f.auth(td_api::make_object<td_api::authorizationStateClosed>());
    REQUIRE(f.errors.size() == 1);
    REQUIRE(f.errors.at(0).code == aw::smlq_sfw::core::ErrorCode::channel_connection_fail);
    REQUIRE_FALSE(f.errors.at(0).message.empty());
}

TEST_CASE("channel_tg: voluntary stop() raises no error event", "[channel_tg][terminal]") {
    TerminalFixture f;
    f.tc.channel->stop().wait();
    f.auth(td_api::make_object<td_api::authorizationStateClosed>());
    f.auth(td_api::make_object<td_api::authorizationStateLoggingOut>());
    REQUIRE(f.errors.empty());
}

namespace {

constexpr auto kPromptTimeout = std::chrono::seconds{2};

/* Drives WaitCode / WaitPassword through the real prompt thread: the provider is scripted per test, the fake client
   records every auth request TDLib would receive. Everything the threads produce is read under `m` after `wait_for`. */
struct PromptFixture {
    std::shared_ptr<aw::tobus::InProcessBus> bus = std::make_shared<aw::tobus::InProcessBus>();
    std::shared_ptr<testing::FakeTdClient> td = std::make_shared<testing::FakeTdClient>();
    std::vector<ctg::AuthCredential> asked;
    std::vector<aw::smlq_sfw::core::channel::ChannelErrorEvent> errors;
    std::optional<aw::tobus::Subscription> error_sub;
    testing::TestChannel tc;
    std::mutex m;
    std::condition_variable cv;

    explicit PromptFixture(ctg::auth_input_fn provider) {
        tc = testing::make_test_channel(
            bus, TelegramConfig{}, std::make_shared<aw::smlq_sfw::core::ITelemetry>(),
            [](const std::string&) -> int { return 0; },
            [this, provider = std::move(provider)](ctg::AuthCredential kind,
                                                   std::stop_token stop) -> std::optional<std::string> {
                {
                    std::scoped_lock lock(m);
                    asked.push_back(kind);
                }
                cv.notify_all();
                return provider(kind, stop);
            },
            [td = td]() -> std::shared_ptr<ctg::ITdClient> { return td; });
        tc.hooks->open_client();
        error_sub = bus->subscribe<aw::smlq_sfw::core::channel::ChannelErrorEvent>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
            [this](aw::smlq_sfw::core::channel::ChannelErrorEvent evt) -> aw::tpl::threading::tasks::Task<void> {
                {
                    std::scoped_lock lock(m);
                    errors.push_back(std::move(evt));
                }
                cv.notify_all();
                co_return;
            });
    }

    static void auth(const testing::TestChannel& tc, td_api::object_ptr<td_api::AuthorizationState> state) {
        tc.hooks->handle_update(td_api::make_object<td_api::updateAuthorizationState>(std::move(state)));
    }

    /* Waits until the prompt thread sent a request of this kind, then inspects it. */
    template <typename Request, typename Inspect>
    bool sent_auth_request(Inspect&& inspect) {
        return td->wait_for_function(Request::ID, kPromptTimeout) &&
               td->with_request<Request>(std::forward<Inspect>(inspect));
    }

    template <typename Predicate>
    bool wait_for(Predicate done) {
        std::unique_lock lock(m);
        return cv.wait_for(lock, kPromptTimeout, [&] { return done(); });
    }
};

} // namespace

TEST_CASE("channel_tg: WaitCode asks the provider and sends checkAuthenticationCode", "[channel_tg][auth][prompt]") {
    PromptFixture f{[](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> { return "12345"; }};
    PromptFixture::auth(f.tc, td_api::make_object<td_api::authorizationStateWaitCode>());

    REQUIRE(f.sent_auth_request<td_api::checkAuthenticationCode>(
        [](const td_api::checkAuthenticationCode& r) { return r.code_ == "12345"; }));
    std::scoped_lock lock(f.m);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::code});
    f.tc.channel->stop().wait();
}

TEST_CASE("channel_tg: WaitPassword sends the whole line, spaces included", "[channel_tg][auth][prompt]") {
    PromptFixture f{
        [](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> { return "two words and more"; }};
    PromptFixture::auth(f.tc, td_api::make_object<td_api::authorizationStateWaitPassword>());

    REQUIRE(f.sent_auth_request<td_api::checkAuthenticationPassword>(
        [](const td_api::checkAuthenticationPassword& r) { return r.password_ == "two words and more"; }));
    std::scoped_lock lock(f.m);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::password});
    f.tc.channel->stop().wait();
}

TEST_CASE("channel_tg: unavailable credential input is a terminal auth failure", "[channel_tg][auth][prompt]") {
    using aw::smlq_sfw::core::ErrorCode;
    PromptFixture f{[](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> { return std::nullopt; }};
    f.tc.hooks->set_authorized(true);
    PromptFixture::auth(f.tc, td_api::make_object<td_api::authorizationStateWaitPassword>());

    REQUIRE(f.wait_for([&] { return f.errors.size() == 1; }));
    std::scoped_lock lock(f.m);
    REQUIRE(f.errors.at(0).code == ErrorCode::channel_auth_fail);
    REQUIRE_FALSE(f.errors.at(0).message.empty());
    REQUIRE_FALSE(f.tc.hooks->authorized());
    REQUIRE(f.td->sent_function_ids().empty());
    f.tc.channel->stop().wait();
}

TEST_CASE("channel_tg: a throwing provider fails closed instead of terminating", "[channel_tg][auth][prompt]") {
    PromptFixture f{[](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> {
        throw std::runtime_error("console exploded");
    }};
    PromptFixture::auth(f.tc, td_api::make_object<td_api::authorizationStateWaitCode>());

    REQUIRE(f.wait_for([&] { return f.errors.size() == 1; }));
    std::scoped_lock lock(f.m);
    REQUIRE(f.errors.at(0).code == aw::smlq_sfw::core::ErrorCode::channel_auth_fail);
    REQUIRE(f.td->sent_function_ids().empty());
    f.tc.channel->stop().wait();
}

/* A provider that never answers until stop is requested: the same shape as a console with nobody typing. */
struct BlockingProvider {
    std::mutex m;
    std::condition_variable cv;
    bool stop_seen = false;

    std::optional<std::string> operator()(ctg::AuthCredential, std::stop_token stop) {
        /* request_stop() runs the callback synchronously on the stopping thread, which is blocked in join(). */
        std::stop_callback on_stop(stop, [this]() {
            {
                std::scoped_lock lock(m);
                stop_seen = true;
            }
            cv.notify_all();
        });
        std::unique_lock lock(m);
        cv.wait(lock, [this]() { return stop_seen; });
        return std::nullopt;
    }
};

TEST_CASE("channel_tg: stop() during a pending prompt is bounded and not an error", "[channel_tg][auth][prompt]") {
    BlockingProvider provider;
    PromptFixture f{[&provider](ctg::AuthCredential k, std::stop_token s) { return provider(k, s); }};
    PromptFixture::auth(f.tc, td_api::make_object<td_api::authorizationStateWaitPassword>());
    REQUIRE(f.wait_for([&] { return f.asked.size() == 1; })); /* the provider is now blocked */

    const auto started = std::chrono::steady_clock::now();
    f.tc.channel->stop().wait();
    const auto elapsed = std::chrono::steady_clock::now() - started;

    REQUIRE(elapsed < kPromptTimeout);
    REQUIRE(provider.stop_seen);
    REQUIRE(f.td->sent_function_ids().empty());
    REQUIRE(f.errors.empty()); /* voluntary shutdown: no terminal event */
}

TEST_CASE("channel_tg: start() opens the client and kicks off auth; stop() joins the receive loop",
          "[channel_tg][lifecycle]") {
    const auto db_path = std::filesystem::temp_directory_path() / "smlq_channel_tg_lifecycle_test";
    std::filesystem::remove_all(db_path);
    TelegramConfig cfg;
    cfg.tdlib_db_path = db_path.string();
    auto fake = std::make_shared<testing::FakeTdClient>();
    auto tc = testing::make_test_channel(
        std::make_shared<aw::tobus::InProcessBus>(), cfg, std::make_shared<aw::smlq_sfw::core::ITelemetry>(),
        [](const std::string&) -> int { return 0; }, no_console(),
        [fake]() -> std::shared_ptr<ctg::ITdClient> { return fake; });
    /* Scripted before start(): the receive thread picks it up as soon as it spins, exactly like a TDLib update. */
    fake->push_update(td_api::make_object<td_api::updateAuthorizationState>(
        td_api::make_object<td_api::authorizationStateWaitTdlibParameters>()));

    tc.channel->start().wait();

    REQUIRE(tc.hooks->running());
    REQUIRE(std::filesystem::is_directory(db_path));
    REQUIRE(fake->wait_for_function(td_api::setTdlibParameters::ID, kPromptTimeout));
    REQUIRE(fake->sent_function_ids() ==
            std::vector<std::int32_t>{td_api::getAuthorizationState::ID, td_api::setTdlibParameters::ID});

    tc.channel->stop().wait();

    REQUIRE_FALSE(tc.hooks->running());
    std::filesystem::remove_all(db_path);
}
