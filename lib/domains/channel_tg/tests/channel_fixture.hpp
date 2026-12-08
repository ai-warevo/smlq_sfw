/** @file channel_fixture.hpp The shared Fixture that drives a started channel through the fake client — test
    support, never public */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef CHANNEL_TG_TESTS_CHANNEL_FIXTURE_HPP
#define CHANNEL_TG_TESTS_CHANNEL_FIXTURE_HPP

/* Test support for channel_tg. Lives in tests/, not include/: it pulls TDLib in through the private client seam, so
   nothing outside the module's tests may include it. Everything is in channel_tg_test, a namespace a case file opens
   with `using namespace channel_tg_test;` inside its own anonymous namespace — so the aliases and helpers reach the
   cases and nothing else. Every case that drives the real channel starts from Fixture. */

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/trace_id.hpp"
#include "platform/secret_string.hpp"
#include "testing.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <stop_token>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace channel_tg_test {

namespace td_api = td::td_api;
namespace core = aw::smlq_sfw::core;
namespace ctg = aw::smlq_sfw::channel_tg;
namespace platform = aw::smlq_sfw::platform;
namespace testing = aw::smlq_sfw::channel_tg::testing;
using aw::smlq_sfw::core::ChatId;
using aw::smlq_sfw::core::ConnectionState;
using aw::smlq_sfw::core::ErrorCode;
using aw::smlq_sfw::core::ReceiveStatus;
using aw::smlq_sfw::core::SendStatus;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::TraceId;
using aw::smlq_sfw::core::channel::Attachment;
using aw::smlq_sfw::core::channel::ChannelErrorEvent;
using aw::smlq_sfw::core::channel::MediaKind;
using aw::smlq_sfw::core::channel::MessageReceivedEvent;
using aw::smlq_sfw::core::channel::OutgoingMessage;
using aw::smlq_sfw::core::channel::SendMessageCommand;
using aw::smlq_sfw::core::channel::SendTypingCommand;

constexpr auto kWait = std::chrono::seconds{2};

constexpr std::int64_t kSelf = 1;
constexpr std::int64_t kHusband = 50;
constexpr std::int64_t kFriend = 60;
constexpr std::int64_t kChat = 500;
/* Telegram's clock for the whole fixture: the unix_time the fake TDLib reports before the session is ready, and the
   date of every message unless a test moves it. A host clock plays no part — the filter never reads one — so a
   "stale" or "fresh" message is one dated before or after this, by exactly as many seconds as the test says. */
constexpr std::int32_t kServerTime = 1'800'000'000; /* 2027-01-15T08:00:00Z, a round, documented instant */
/* Telegram's per-message text limit, in characters. */
constexpr std::size_t kLimit = 4096;

inline ctg::auth_input_fn no_console() {
    return [](ctg::AuthCredential, std::stop_token) -> std::optional<platform::SecretString> { return std::nullopt; };
}

/* The operator's answer as it crosses the prompt seam: one container, wiped when its last owner drops it. */
using SecretAnswer = std::optional<platform::SecretString>;

inline SecretAnswer answer_from(std::string_view value) {
    return platform::SecretString{value};
}

inline TelegramConfig husband_config() {
    TelegramConfig c;
    c.husband_user_id = kHusband;
    return c;
}

/* With telegram.receive_failure_limit set, for the receive loop's exception boundary. */
inline TelegramConfig receive_limit_config(int limit) {
    TelegramConfig c = husband_config();
    c.receive_failure_limit = limit;
    return c;
}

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

/* Written from the receive, prompt and test threads. Accessors return copies under the lock, so a test may read at
   any time; settle() or stop() is still what makes a snapshot complete. */
struct RecordingTelemetry final : aw::smlq_sfw::core::ITelemetry {
    void set_authorized(bool value) override {
        std::scoped_lock lock(m_);
        auth_.push_back(value);
    }
    void set_connection_state(ConnectionState s) override {
        std::scoped_lock lock(m_);
        connection_.push_back(s);
    }
    void message_received(ReceiveStatus s) override {
        std::scoped_lock lock(m_);
        received_.push_back(s);
    }
    void message_sent(SendStatus s) override {
        std::scoped_lock lock(m_);
        sent_.push_back(s);
    }
    [[nodiscard]] std::vector<bool> auth() const {
        std::scoped_lock lock(m_);
        return auth_;
    }
    [[nodiscard]] std::vector<ConnectionState> connection() const {
        std::scoped_lock lock(m_);
        return connection_;
    }
    [[nodiscard]] std::vector<ReceiveStatus> received() const {
        std::scoped_lock lock(m_);
        return received_;
    }
    [[nodiscard]] std::vector<SendStatus> sent() const {
        std::scoped_lock lock(m_);
        return sent_;
    }

private:
    mutable std::mutex m_;
    std::vector<bool> auth_;
    std::vector<ConnectionState> connection_;
    std::vector<ReceiveStatus> received_;
    std::vector<SendStatus> sent_;
};

/* A regular user: what a test user is unless the test says otherwise. */
inline td_api::object_ptr<td_api::user> make_user(std::int64_t id) {
    auto u = td_api::make_object<td_api::user>();
    u->id_ = id;
    u->type_ = td_api::make_object<td_api::userTypeRegular>();
    return u;
}

/* What the channel built for a sent sendMessage: its text, and the message it replies to. */
inline std::string text_of(const td_api::sendMessage& s) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI; other content fails
    return static_cast<const td_api::inputMessageText&>(*s.input_message_content_).text_->text_;
}

inline std::optional<std::int64_t> reply_of(const td_api::sendMessage& s) {
    if (!s.reply_to_ || s.reply_to_->get_id() != td_api::inputMessageReplyToMessage::ID) return std::nullopt;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
    return static_cast<const td_api::inputMessageReplyToMessage&>(*s.reply_to_).message_id_;
}

/* Code points of a UTF-8 text, to assert that every part stays within Telegram's limit. */
inline std::size_t code_points(std::string_view text) {
    return static_cast<std::size_t>(
        std::ranges::count_if(text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

/* U+00E9 (LATIN SMALL LETTER E WITH ACUTE): two bytes, one UTF-16 unit. */
constexpr std::string_view kTwoByte = "\xC3\xA9";
/* U+1F600: four bytes, two UTF-16 units — the character that makes the two counts differ. */
constexpr std::string_view kAstral = "\xF0\x9F\x98\x80";

/* Captures what the channel logs for one test (testing.hpp). Declare it before the Fixture, so the channel is
    stopped before the sink goes away. */
using testing::LogCapture;

/* A started channel driven through its real receive loop. Everything a test queues goes into the fake client;
   settle() returns once the loop has acted on all of it. */
struct Fixture {
    std::shared_ptr<RecordingTelemetry> telemetry = std::make_shared<RecordingTelemetry>();
    /* InProcessBus unless the test injects another transport, e.g. RefusingBus. */
    std::shared_ptr<aw::tobus::IEventBus> bus;
    std::shared_ptr<testing::FakeTdClient> td = std::make_shared<testing::FakeTdClient>();
    std::shared_ptr<testing::FakeClock> clock = std::make_shared<testing::FakeClock>();
    std::filesystem::path db_path = std::filesystem::temp_directory_path() / "smlq_channel_tg_test_db";
    std::unique_ptr<aw::smlq_sfw::core::channel::IChannel> channel;
    std::optional<aw::tobus::Subscription> message_sub;
    std::optional<aw::tobus::Subscription> error_sub;
    /* Bus handlers run concurrently on the pool, so these are guarded and read back as copies. */
    std::vector<MessageReceivedEvent> got_;
    std::vector<ChannelErrorEvent> errors_;
    std::vector<ctg::AuthCredential> asked;
    bool is_authorized = false;
    std::int64_t next_id = 1000;
    std::mutex mutex;
    std::condition_variable cv;

    explicit Fixture(
        TelegramConfig config = husband_config(), ctg::auth_input_fn provider = no_console(),
        ctg::qr_renderer_fn qr_renderer = [](const std::string&) -> int { return 0; }, bool keep_start_traffic = false,
        std::chrono::milliseconds shutdown_step_timeout = std::chrono::milliseconds{0},
        std::shared_ptr<aw::tobus::IEventBus> custom_bus = {})
        : bus(custom_bus ? std::move(custom_bus) : std::make_shared<aw::tobus::InProcessBus>()) {
        config.tdlib_db_path = db_path.string();
        channel = testing::make_test_channel(
            bus, config, telemetry, std::move(qr_renderer),
            [this, provider = std::move(provider)](ctg::AuthCredential kind,
                                                   std::stop_token stop) -> std::optional<platform::SecretString> {
                {
                    std::scoped_lock lock(mutex);
                    asked.push_back(kind);
                }
                cv.notify_all();
                return provider(kind, stop);
            },
            [td = td]() -> std::shared_ptr<ctg::ITdClient> { return td; },
            [c = clock]() -> std::chrono::steady_clock::time_point { return c->t; },
            /* The factory's default, spelled out because the budget after it is positional. */
            core::make_trace_id_fn(std::make_shared<testing::LockedTraceIdSource>()), shutdown_step_timeout);
        message_sub = bus->subscribe<MessageReceivedEvent>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [this](MessageReceivedEvent evt) -> aw::tpl::threading::tasks::Task<void> {
                {
                    std::scoped_lock lock(mutex);
                    got_.push_back(std::move(evt));
                }
                co_return;
            });
        error_sub = bus->subscribe<ChannelErrorEvent>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [this](ChannelErrorEvent evt) -> aw::tpl::threading::tasks::Task<void> {
                {
                    std::scoped_lock lock(mutex);
                    errors_.push_back(std::move(evt));
                }
                cv.notify_all();
                co_return;
            });
        channel->start().wait();
        /* TDLib names every chat and user before any message can; the standard ids are known from the start. */
        know_chat(kChat, td_api::make_object<td_api::chatTypePrivate>());
        know_user(kHusband);
        know_user(kFriend);
        know_user(kSelf);
        settle();
        /* Forget start()'s kick so every test asserts on exactly its own traffic — unless the test is about it. */
        if (!keep_start_traffic) td->clear_sent();
    }

    ~Fixture() {
        channel->stop().wait();
        std::error_code ec;
        std::filesystem::remove_all(db_path, ec);
    }

    [[nodiscard]] std::vector<MessageReceivedEvent> published() {
        std::scoped_lock lock(mutex);
        return got_;
    }

    [[nodiscard]] std::vector<ChannelErrorEvent> reported_errors() {
        std::scoped_lock lock(mutex);
        return errors_;
    }

    /* Quiescence point: the loop is back in receive() with an empty inbox, and every event it published is handled. */
    void settle() const {
        REQUIRE(td->wait_idle(kWait));
        bus->drain().wait();
    }

    /* What TDLib promises before any message names a chat or a user: updateNewChat with the chat's type,
       updateUser with the user's. Each chat is announced once, as TDLib does: make_msg announces a chat it has
       not yet as private, so a test about the filter's use of these facts announces another type — or nothing,
       through announce_chat = false — itself. */
    std::unordered_set<std::int64_t> announced_chats;

    void know_chat(std::int64_t chat, td_api::object_ptr<td_api::ChatType> type) {
        announced_chats.insert(chat);
        auto c = td_api::make_object<td_api::chat>();
        c->id_ = chat;
        c->type_ = std::move(type);
        td->push_update(td_api::make_object<td_api::updateNewChat>(std::move(c)));
    }

    /* A regular user unless told otherwise; never a contact — that fact is the getContacts answer's. */
    void know_user(std::int64_t user, td_api::object_ptr<td_api::UserType> type = nullptr) const {
        auto u = make_user(user);
        if (type) u->type_ = std::move(type);
        td->push_update(td_api::make_object<td_api::updateUser>(std::move(u)));
    }

    /* Dated at the server's "now", so the backlog filter cannot drop it: the boundary and the date are the same
       second, which the strict comparison passes — a message sent within the start-up second. Unless told not to,
       a chat the channel has not heard of is announced first as a private chat — what TDLib did before any
       message named it. */
    td_api::object_ptr<td_api::message> make_msg(std::int64_t chat, std::int64_t sender, const std::string& text,
                                                 bool outgoing = false, bool announce_chat = true) {
        if (announce_chat && !announced_chats.contains(chat)) {
            know_chat(chat, td_api::make_object<td_api::chatTypePrivate>());
        }
        auto m = td_api::make_object<td_api::message>();
        m->id_ = next_id++;
        m->chat_id_ = chat;
        m->is_outgoing_ = outgoing;
        m->date_ = kServerTime;
        m->sender_id_ = td_api::make_object<td_api::messageSenderUser>(sender);
        auto content = td_api::make_object<td_api::messageText>();
        content->text_ = td_api::make_object<td_api::formattedText>();
        content->text_->text_ = text;
        m->content_ = std::move(content);
        return m;
    }

    void feed(td_api::object_ptr<td_api::message> m) const {
        td->push_update(td_api::make_object<td_api::updateNewMessage>(std::move(m)));
        settle();
    }

    /* A message from a chat the channel has heard nothing about: what the filter does with it is the test. */
    void feed_unannounced(std::int64_t chat, std::int64_t sender, const std::string& text) {
        feed(make_msg(chat, sender, text, false, false));
    }

    /* Feeds n messages from one sender before settling. */
    void feed_n(std::int64_t sender, int n) {
        for (int i = 0; i < n; ++i)
            td->push_update(td_api::make_object<td_api::updateNewMessage>(make_msg(kChat, sender, "x")));
        settle();
    }

    /* An accepted message is the only path to a published event; every rejection ends in `filtered` or silence. */
    bool feed_accepts(std::int64_t chat, std::int64_t sender, const std::string& text) {
        const auto before = published().size();
        feed(make_msg(chat, sender, text));
        return published().size() == before + 1;
    }

    /* The same message delivered again, as TDLib does through more than one path. */
    void feed_duplicate(std::int64_t chat, std::int64_t sender, std::int64_t id) {
        auto m = make_msg(chat, sender, "again");
        m->id_ = id;
        feed(std::move(m));
    }

    void push_state(td_api::object_ptr<td_api::AuthorizationState> state) const {
        td->push_update(td_api::make_object<td_api::updateAuthorizationState>(std::move(state)));
    }

    /* TDLib's get_current_state reports unix_time before any authorization state, so a Ready delivered through
       here is preceded by the clock; authorize_without_clock() is the one deliberate exception. */
    void auth(td_api::object_ptr<td_api::AuthorizationState> state) const {
        if (state && state->get_id() == td_api::authorizationStateReady::ID) server_time(kServerTime);
        push_state(std::move(state));
        settle();
    }

    /* What TDLib does before the session is ready: reports its clock (get_current_state sends unix_time with the
       first updates, and again whenever the server offset moves). */
    void server_time(std::int64_t t) const {
        td->push_update(td_api::make_object<td_api::updateOption>(
            "unix_time", td_api::make_object<td_api::optionValueInteger>(static_cast<std::int32_t>(t))));
    }

    /* Authorization is what makes TDLib ask for getMe and getContacts; idempotent. */
    void authorize() {
        if (is_authorized) return;
        auth(td_api::make_object<td_api::authorizationStateReady>());
        is_authorized = true;
    }

    /* Ready without a clock first: the channel must fail closed rather than date messages against nothing. */
    void authorize_without_clock() {
        push_state(td_api::make_object<td_api::authorizationStateReady>());
        settle();
        is_authorized = true;
    }

    /* TDLib has named every user it answers with before the answer; the fixture says so first. */
    void load_contacts(std::vector<std::int64_t> ids) {
        authorize();
        for (const auto id : ids)
            know_user(id);
        td->respond<td_api::getContacts>(
            td_api::make_object<td_api::users>(static_cast<std::int32_t>(ids.size()), std::move(ids)));
        settle();
    }

    /* A contact added or removed, the way TDLib reports it. */
    void contact_change(std::int64_t id, bool is_contact) const {
        auto u = make_user(id);
        u->is_contact_ = is_contact;
        td->push_update(td_api::make_object<td_api::updateUser>(std::move(u)));
        settle();
    }

    void set_self(std::int64_t id) {
        authorize();
        td->respond<td_api::getMe>(make_user(id));
        settle();
    }

    /* Outbound traffic reaches the channel the way it does in production: as a command on the bus. settle() lets
       the handler run to completion before the test reads the fake client. */
    void send(OutgoingMessage m, TraceId trace = "0123456789abcdef") const {
        SendMessageCommand cmd;
        cmd.trace_id = std::move(trace);
        cmd.message = std::move(m);
        bus->publish(std::move(cmd));
        settle();
    }

    void send_typing(ChatId chat, TraceId trace = "0123456789abcdef") const {
        SendTypingCommand cmd;
        cmd.trace_id = std::move(trace);
        cmd.chat_id = chat;
        bus->publish(std::move(cmd));
        settle();
    }

    void send_x() const {
        OutgoingMessage m;
        m.chat_id = kChat;
        m.text = "x";
        send(std::move(m));
    }

    /* One "x" to any chat, under the given trace. */
    void send_to(std::int64_t chat, TraceId trace = "0123456789abcdef") const {
        OutgoingMessage m;
        m.chat_id = chat;
        m.text = "x";
        send(std::move(m), std::move(trace));
    }

    [[nodiscard]] std::size_t sends_to(std::int64_t chat) const {
        return td->count_where<td_api::sendMessage>([&](const td_api::sendMessage& s) { return s.chat_id_ == chat; });
    }

    [[nodiscard]] std::size_t count_sent(std::int32_t function_id) const {
        return static_cast<std::size_t>(std::ranges::count(td->sent_function_ids(), function_id));
    }

    bool wait_for_errors(std::size_t n) {
        std::unique_lock lock(mutex);
        return cv.wait_for(lock, kWait, [&]() { return errors_.size() >= n; });
    }

    bool wait_for_asked(std::size_t n, std::chrono::milliseconds timeout = kWait) {
        std::unique_lock lock(mutex);
        return cv.wait_for(lock, timeout, [&]() { return asked.size() >= n; });
    }
};

} // namespace channel_tg_test

#endif // CHANNEL_TG_TESTS_CHANNEL_FIXTURE_HPP
