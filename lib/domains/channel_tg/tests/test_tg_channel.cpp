#include "channel_tg/tg_channel.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/trace_id.hpp"
#include "smlq_sfw/build_info.hpp"
#include "testing.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_set>
#include <vector>

namespace td_api = td::td_api;
namespace build = aw::smlq_sfw::build;
namespace core = aw::smlq_sfw::core;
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
using aw::smlq_sfw::core::channel::ChannelErrorEvent;
using aw::smlq_sfw::core::channel::MediaKind;
using aw::smlq_sfw::core::channel::MessageReceivedEvent;
using aw::smlq_sfw::core::channel::OutgoingMessage;
using aw::smlq_sfw::core::channel::SendMessageCommand;
using aw::smlq_sfw::core::channel::SendTypingCommand;

namespace {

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

ctg::auth_input_fn no_console() {
    return [](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> { return std::nullopt; };
}

TelegramConfig husband_config() {
    TelegramConfig c;
    c.husband_user_id = kHusband;
    return c;
}

/* With telegram.receive_failure_limit set, for the receive loop's exception boundary. */
TelegramConfig receive_limit_config(int limit) {
    TelegramConfig c = husband_config();
    c.receive_failure_limit = limit;
    return c;
}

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
td_api::object_ptr<td_api::user> make_user(std::int64_t id) {
    auto u = td_api::make_object<td_api::user>();
    u->id_ = id;
    u->type_ = td_api::make_object<td_api::userTypeRegular>();
    return u;
}

/* What the channel built for a sent sendMessage: its text, and the message it replies to. */
std::string text_of(const td_api::sendMessage& s) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI; other content fails
    return static_cast<const td_api::inputMessageText&>(*s.input_message_content_).text_->text_;
}

std::optional<std::int64_t> reply_of(const td_api::sendMessage& s) {
    if (!s.reply_to_ || s.reply_to_->get_id() != td_api::inputMessageReplyToMessage::ID) return std::nullopt;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
    return static_cast<const td_api::inputMessageReplyToMessage&>(*s.reply_to_).message_id_;
}

/* Code points of a UTF-8 text, to assert that every part stays within Telegram's limit. */
std::size_t code_points(std::string_view text) {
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
                                                   std::stop_token stop) -> std::optional<std::string> {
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
            core::make_trace_id_fn(std::make_shared<core::SequentialTraceIdSource>()), shutdown_step_timeout);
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

} // namespace

TEST_CASE("channel_tg: factory builds a channel", "[channel_tg]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    REQUIRE(aw::smlq_sfw::channel_tg::create_channel(bus, TelegramConfig{},
                                                     std::make_shared<aw::smlq_sfw::core::ITelemetry>()) != nullptr);
}

TEST_CASE("channel_tg: accept filter", "[channel_tg][filter]") {
    Fixture f;
    /* TDLib delivers no message before the session is ready, and the backlog boundary is cut at ready: a
       filter test is about a live session unless it says otherwise. */
    f.authorize();
    const auto k = kChat;

    SECTION("stranger rejected before contacts load") {
        REQUIRE_FALSE(f.feed_accepts(k, kFriend, "hi"));
    }
    SECTION("husband accepted before contacts load") {
        REQUIRE(f.feed_accepts(k, kHusband, "hi"));
    }
    SECTION("stranger rejected after a getContacts error") {
        f.authorize();
        f.td->respond<td_api::getContacts>(td_api::make_object<td_api::error>(500, "network"));
        f.settle();
        REQUIRE_FALSE(f.feed_accepts(k, kFriend, "hi"));
        REQUIRE(f.feed_accepts(k, kHusband, "hi"));
    }
    SECTION("outgoing dropped") {
        /* An own echo leaves no trace at all, so a husband message behind it proves the loop went past it. */
        f.td->push_update(td_api::make_object<td_api::updateNewMessage>(f.make_msg(k, kFriend, "mine", true)));
        f.feed(f.make_msg(k, kHusband, "after"));
        REQUIRE(f.published().size() == 1);
        REQUIRE(f.published().at(0).message.text == "after");
        /* Only the husband's message is inbound traffic; the echo is not even counted. */
        REQUIRE(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::accepted});
    }
    SECTION("self-sent dropped") {
        /* kSelf is a contact here, so only the getMe result can be what drops it. */
        f.load_contacts({kSelf});
        f.set_self(kSelf);
        REQUIRE_FALSE(f.feed_accepts(k, kSelf, "hi"));
    }
    SECTION("non-contact dropped once contacts are loaded") {
        f.load_contacts({kFriend});
        REQUIRE(f.feed_accepts(k, kFriend, "hi"));
        REQUIRE(f.feed_accepts(k, kHusband, "hi"));
        REQUIRE_FALSE(f.feed_accepts(k, 999, "hi"));
    }
    SECTION("non-text content dropped") {
        auto m = f.make_msg(k, kHusband, "x");
        m->content_ = td_api::make_object<td_api::messageContactRegistered>();
        f.feed(std::move(m));
        m = f.make_msg(k, kHusband, "x");
        m->content_ = nullptr;
        f.feed(std::move(m));
        REQUIRE(f.published().empty());
        REQUIRE(f.telemetry->received() ==
                std::vector<ReceiveStatus>{ReceiveStatus::filtered, ReceiveStatus::filtered});
    }
    SECTION("backlog older than the server-time boundary dropped") {
        auto m = f.make_msg(k, kHusband, "old");
        m->date_ = kServerTime - (3 * 3600);
        f.feed(std::move(m));
        REQUIRE(f.published().empty());
        REQUIRE(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered});
    }
    SECTION("backlog boundary is Telegram's clock, so the host clock's skew is irrelevant: 60 s each way") {
        /* The old filter compared msg.date_ with the host's wall clock at start(). A host 60 s ahead dropped every
           message of its first minute as backlog; a host 60 s behind answered the last minute of the backlog. The
           boundary is now the unix_time TDLib reported when the session became ready, and no host clock is read, so
           the same date sequence passes both ways: dated at the server's now it is live, 60 s before it is backlog,
           whatever the host thinks the time is. */
        auto live = f.make_msg(k, kHusband, "live");
        live->date_ = kServerTime;
        f.feed(std::move(live));
        auto stale = f.make_msg(k, kHusband, "stale");
        stale->date_ = kServerTime - 60;
        f.feed(std::move(stale));
        REQUIRE(f.published().size() == 1);
        REQUIRE(f.published().at(0).message.text == "live");
        REQUIRE(f.telemetry->received() ==
                std::vector<ReceiveStatus>{ReceiveStatus::accepted, ReceiveStatus::filtered});
    }
    SECTION("a later unix_time update moves the boundary for the next authorization only") {
        /* The boundary is cut at ready and held: TDLib re-sends unix_time when its offset moves, and a message that
           was live when it arrived must not turn into backlog because the clock was corrected afterwards. */
        f.server_time(kServerTime + 600);
        f.settle();
        auto m = f.make_msg(k, kHusband, "dated before the correction");
        m->date_ = kServerTime + 5;
        f.feed(std::move(m));
        REQUIRE(f.published().size() == 1);
    }
    SECTION("duplicates dropped") {
        auto m = f.make_msg(k, kHusband, "dup");
        const auto id = m->id_;
        f.feed(std::move(m));
        f.feed_duplicate(k, kHusband, id);
        REQUIRE(f.published().size() == 1);
        REQUIRE(f.telemetry->received() ==
                std::vector<ReceiveStatus>{ReceiveStatus::accepted, ReceiveStatus::filtered});
    }
    SECTION("dedup cache stays bounded and still accepts fresh ids") {
        /* Past the 128-entry cache every message is new; refilling the husband bucket keeps the limiter out of the way. */
        for (int i = 0; i < 130; ++i) {
            f.feed(f.make_msg(k, kHusband, "n"));
            f.clock->advance(std::chrono::milliseconds(600));
        }
        REQUIRE(f.published().size() == 130);
    }
    SECTION("dedup cache evicts the oldest entry, not the smallest key") {
        /* 128 messages from eight chats fill the cache, spaced so the husband bucket refills. */
        std::vector<std::int64_t> ids;
        for (int i = 0; i < 128; ++i) {
            auto m = f.make_msg(500 + (i % 8), kHusband, "n");
            ids.push_back(m->id_);
            f.feed(std::move(m));
            f.clock->advance(std::chrono::milliseconds(600));
        }
        REQUIRE(f.published().size() == 128);
        /* Chat 100 with id 1 sorts below every cached pair: the former std::set erased this very insertion. */
        auto m = f.make_msg(100, kHusband, "small");
        m->id_ = 1;
        f.feed(std::move(m));
        REQUIRE(f.published().size() == 129);
        f.feed_duplicate(100, kHusband, 1);
        REQUIRE(f.published().size() == 129);
        /* What went is the first message cached, not the one with the smallest key. */
        f.clock->advance(std::chrono::milliseconds(600));
        f.feed_duplicate(500, kHusband, ids.at(0));
        REQUIRE(f.published().size() == 130);
    }
    SECTION("a message is remembered for ten minutes on the injected clock") {
        auto m = f.make_msg(k, kHusband, "ttl");
        const auto id = m->id_;
        f.feed(std::move(m));
        REQUIRE(f.published().size() == 1);
        f.clock->advance(std::chrono::minutes(10) - std::chrono::seconds{1});
        f.feed_duplicate(k, kHusband, id);
        REQUIRE(f.published().size() == 1);
        f.clock->advance(std::chrono::seconds{2});
        f.feed_duplicate(k, kHusband, id);
        REQUIRE(f.published().size() == 2);
    }
    SECTION("non-user sender is rejected") {
        auto m = f.make_msg(k, kHusband, "x");
        m->sender_id_ = td_api::make_object<td_api::messageSenderChat>(k);
        f.feed(std::move(m));
        REQUIRE(f.published().empty());
        REQUIRE(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered});
    }
}

TEST_CASE("channel_tg: husband id 0 is not an implicit contact", "[channel_tg][filter]") {
    Fixture f{TelegramConfig{}};
    f.load_contacts({9});
    REQUIRE(f.feed_accepts(kChat, 9, "hi"));
    REQUIRE_FALSE(f.feed_accepts(kChat, 0, "hi"));
}

/* The filter infers nothing from an id: a chat is what updateNewChat said, a sender what updateUser said, and
   TDLib guarantees both before any message names them — so what it has not said is dropped, not guessed. */
TEST_CASE("channel_tg: chat and sender types come from TDLib, never from the id", "[channel_tg][filter][log]") {
    /* Declared before the Fixture, so the channel is stopped before the sink goes away. */
    LogCapture logs;
    const auto k = kChat;

    SECTION("a basic group, a supergroup and a secret chat are dropped by the type TDLib gave them") {
        Fixture f;
        f.authorize();
        f.know_chat(-100, td_api::make_object<td_api::chatTypeBasicGroup>());
        f.know_chat(-200, td_api::make_object<td_api::chatTypeSupergroup>());
        f.know_chat(-300, td_api::make_object<td_api::chatTypeSecret>());
        f.feed_unannounced(-100, kHusband, "hi");
        f.feed_unannounced(-200, kHusband, "hi");
        f.feed_unannounced(-300, kHusband, "hi");
        REQUIRE(f.published().empty());
        REQUIRE(f.telemetry->received() == std::vector<ReceiveStatus>(3, ReceiveStatus::filtered));
        REQUIRE(logs.line_containing(spdlog::level::debug, "not a private chat chat=-200 msg=")
                    .contains("chat_type=supergroup"));
    }
    SECTION("a chat TDLib has not named is dropped until updateNewChat says it is private") {
        Fixture f;
        f.authorize();
        f.feed_unannounced(700, kHusband, "hi");
        REQUIRE(f.published().empty());
        REQUIRE(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered});
        f.know_chat(700, td_api::make_object<td_api::chatTypePrivate>());
        f.feed_unannounced(700, kHusband, "hi");
        REQUIRE(f.published().size() == 1);
    }
    SECTION("a bot contact and a deleted husband are dropped, allowlist or not, and the drop names the type") {
        Fixture f;
        f.load_contacts({kFriend});
        f.know_user(kFriend, td_api::make_object<td_api::userTypeBot>());
        f.feed_unannounced(k, kFriend, "hi");
        f.know_user(kHusband, td_api::make_object<td_api::userTypeDeleted>());
        f.feed_unannounced(k, kHusband, "hi");
        REQUIRE(f.published().empty());
        REQUIRE(f.telemetry->received() == std::vector<ReceiveStatus>(2, ReceiveStatus::filtered));
        REQUIRE(logs.line_containing(spdlog::level::debug, "sender is not a regular user").contains("user_type=bot"));
        /* By sender, so the line is the drop and not the Trace of updateUser that reported the type. */
        REQUIRE_FALSE(
            logs.line_containing(spdlog::level::debug, fmt::format("sender={} user_type=deleted", kHusband)).empty());
    }
    SECTION("a pinned husband is dropped until updateUser names him, then accepted") {
        TelegramConfig config = husband_config();
        config.husband_user_id = 77;
        Fixture f{config};
        f.authorize();
        f.feed_unannounced(k, 77, "hi");
        REQUIRE(f.published().empty());
        REQUIRE(logs.line_containing(spdlog::level::debug, "sender type not known yet").contains("sender=77"));
        f.know_user(77);
        REQUIRE(f.feed_accepts(k, 77, "hi"));
    }
}

/* The allowlist is access control, so it follows Telegram live: updateUser is how a contact added or removed
   reaches the client, and a re-authorisation must not carry ids from the previous session's set. */
TEST_CASE("channel_tg: the allowlist follows updateUser", "[channel_tg][filter][contacts]") {
    const auto k = kChat;

    SECTION("a contact removed via updateUser is rejected afterwards") {
        Fixture f;
        f.load_contacts({kFriend});
        REQUIRE(f.feed_accepts(k, kFriend, "hi"));
        f.contact_change(kFriend, false);
        REQUIRE_FALSE(f.feed_accepts(k, kFriend, "hi"));
        /* The filter closed for that one id, not for everyone. */
        REQUIRE(f.feed_accepts(k, kHusband, "hi"));
    }
    SECTION("a contact added via updateUser is accepted") {
        Fixture f;
        f.load_contacts({});
        REQUIRE_FALSE(f.feed_accepts(k, kFriend, "hi"));
        f.contact_change(kFriend, true);
        REQUIRE(f.feed_accepts(k, kFriend, "hi"));
    }
    SECTION("the husband survives an is_contact = false update") {
        Fixture f;
        f.authorize();
        f.contact_change(kHusband, false);
        REQUIRE(f.feed_accepts(k, kHusband, "hi"));
    }
    SECTION("the husband stays when he was a loaded contact too") {
        Fixture f;
        f.load_contacts({kHusband, kFriend});
        f.contact_change(kHusband, false);
        REQUIRE(f.feed_accepts(k, kHusband, "hi"));
        /* Only the husband was reported; the other contact is untouched. */
        REQUIRE(f.feed_accepts(k, kFriend, "hi"));
    }
    SECTION("the allowlist is rebuilt from scratch on every authorizationStateReady") {
        Fixture f;
        f.load_contacts({kFriend});
        REQUIRE(f.feed_accepts(k, kFriend, "hi"));
        /* A second ready state: the answer no longer names kFriend. */
        f.auth(td_api::make_object<td_api::authorizationStateReady>());
        f.td->respond<td_api::getContacts>(td_api::make_object<td_api::users>(0, std::vector<std::int64_t>{}));
        f.settle();
        REQUIRE_FALSE(f.feed_accepts(k, kFriend, "hi"));
        REQUIRE(f.feed_accepts(k, kHusband, "hi"));
        /* The fresh set is live again: the same id can still be added and removed through updateUser. */
        f.contact_change(kFriend, true);
        REQUIRE(f.feed_accepts(k, kFriend, "hi"));
        f.contact_change(kFriend, false);
        REQUIRE_FALSE(f.feed_accepts(k, kFriend, "hi"));
    }
    SECTION("an update that changes nothing changes nothing") {
        Fixture f;
        f.load_contacts({kFriend});
        f.contact_change(kFriend, true); /* already a contact */
        f.contact_change(999, false);    /* never was one */
        REQUIRE(f.feed_accepts(k, kFriend, "hi"));
        REQUIRE_FALSE(f.feed_accepts(k, 999, "hi"));
    }
    SECTION("a null user payload is ignored") {
        Fixture f;
        f.authorize();
        f.td->push_update(td_api::make_object<td_api::updateUser>(nullptr));
        f.settle();
        REQUIRE(f.feed_accepts(k, kHusband, "hi"));
    }
}

TEST_CASE("channel_tg: contact changes are logged at debug", "[channel_tg][filter][contacts][log]") {
    /* Declared before the Fixture, so the channel is stopped before the sink goes away. */
    LogCapture logs;
    Fixture f;
    f.load_contacts({kFriend});
    f.contact_change(kFriend, false);
    f.contact_change(kFriend, true);

    /* The level is asserted, not just the text: a change is a Debug line, with the id and the new size. */
    const auto removed = logs.line_containing(spdlog::level::debug, "contact removed");
    REQUIRE(removed.contains(fmt::format("user={}", kFriend)));
    REQUIRE(removed.contains("allowlist_size=1")); /* the husband alone */
    const auto added = logs.line_containing(spdlog::level::debug, "contact added");
    REQUIRE(added.contains(fmt::format("user={}", kFriend)));
    REQUIRE(added.contains("allowlist_size=2"));
}

TEST_CASE("channel_tg: updateNewMessage publishes MessageReceivedEvent", "[channel_tg][dispatch]") {
    Fixture f;
    f.load_contacts({kFriend});
    /* Dated a day after the server's now, in Unix seconds like TDLib's int32 date_, so the backlog filter passes it;
       the event must carry that date, not the epoch default a subscriber could not tell from a real one. */
    const auto sent = static_cast<std::int64_t>(kServerTime) + (std::int64_t{24} * 3600);
    auto first = f.make_msg(kChat, kFriend, "hello");
    first->date_ = static_cast<std::int32_t>(sent);
    f.feed(std::move(first));
    f.feed(f.make_msg(kChat, kFriend, "again"));

    REQUIRE(f.published().size() == 2);
    REQUIRE(f.published().at(0).message.text == "hello");
    REQUIRE(f.published().at(0).message.chat_id == kChat);
    REQUIRE(f.published().at(0).message.sender_user_id == kFriend);
    REQUIRE(f.published().at(0).message.received_at == std::chrono::sys_seconds{std::chrono::seconds{sent}});
    /* Inbound trace ids come from the injected source and follow the core::TraceId contract. */
    for (const auto& evt : f.published()) {
        REQUIRE(core::is_trace_id(evt.trace_id));
    }
}

TEST_CASE("channel_tg: rejected / empty messages are not published", "[channel_tg][dispatch]") {
    Fixture f;
    f.authorize();
    /* The last message is accepted, so the loop provably processed the three before it and carried on. */
    f.feed(f.make_msg(kChat, kHusband, "", false));
    f.know_chat(-5, td_api::make_object<td_api::chatTypeBasicGroup>());
    f.feed(f.make_msg(-5, kHusband, "group"));
    f.feed(f.make_msg(kChat, kHusband, "mine", true));
    f.feed(f.make_msg(kChat, kHusband, "good"));
    REQUIRE(f.published().size() == 1);
    REQUIRE(f.published().at(0).message.text == "good");
}

TEST_CASE("channel_tg: null update payloads are ignored", "[channel_tg][dispatch]") {
    Fixture f;
    f.td->push_update(td_api::make_object<td_api::updateNewMessage>(nullptr));
    f.td->push_update(nullptr);
    f.settle();
    REQUIRE(f.published().empty());
    REQUIRE(f.telemetry->received().empty());
}

TEST_CASE("channel_tg: unrelated updates are tolerated", "[channel_tg][dispatch]") {
    Fixture f;
    f.td->push_update(td_api::make_object<td_api::updateOption>("x", nullptr));
    f.td->push_update(td_api::make_object<td_api::updateAnimationSearchParameters>("p", std::vector<std::string>{}));
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.published().empty());
    REQUIRE(f.td->sent_function_ids().empty());
}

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

TEST_CASE("channel_tg: authorization state transitions", "[channel_tg][auth]") {
    TelegramConfig configured;
    configured.api_id = 12345; /* obviously fake: never the sample pair from Telegram's docs */
    configured.api_hash = "abcdef0123456789abcdef0123456789";
    Fixture f{configured};
    auto no_requests = [&]() { return f.td->sent_function_ids().empty(); };

    /* Every state is driven through the real receive loop; the fake client records exactly what TDLib would get. */
    SECTION("wait parameters sends setTdlibParameters with the configured credentials and the built version") {
        f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::setTdlibParameters::ID});
        REQUIRE(f.td->with_request<td_api::setTdlibParameters>([&](const td_api::setTdlibParameters& p) {
            return p.api_id_ == 12345 && p.api_hash_ == "abcdef0123456789abcdef0123456789" &&
                   p.database_directory_ == f.db_path.string() && p.use_message_database_ && !p.use_test_dc_ &&
                   p.application_version_ == build::kVersion;
        }));
    }
    SECTION("wait phone number without telegram.phone asks for a QR code, nothing else") {
        f.auth(td_api::make_object<td_api::authorizationStateWaitPhoneNumber>());
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::requestQrCodeAuthentication::ID});
    }
    SECTION("ready marks channel authorized and fetches own id and contacts") {
        f.auth(td_api::make_object<td_api::authorizationStateReady>());
        REQUIRE(f.telemetry->auth() == std::vector<bool>{true});
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::getMe::ID, td_api::getContacts::ID});
    }
    SECTION("closing and logging out send nothing") {
        f.auth(td_api::make_object<td_api::authorizationStateClosing>());
        f.auth(td_api::make_object<td_api::authorizationStateLoggingOut>());
        REQUIRE(no_requests());
        REQUIRE(f.telemetry->auth() == std::vector<bool>{false});
    }
    SECTION("a state this build cannot satisfy is terminal") {
        f.auth(td_api::make_object<td_api::authorizationStateWaitEmailAddress>(false, false));
        REQUIRE(no_requests());
        REQUIRE(f.reported_errors().size() == 1);
        REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    }
    SECTION("ready without a reported clock is terminal: messages could not be dated against anything") {
        /* TDLib sends unix_time with its first updates, so reaching ready without one means a TDLib this build
           cannot date messages against. Answering everything would answer the backlog; dropping everything would
           be a silent bot. Fail closed: one terminal error, no getMe, nothing accepted afterwards. */
        f.authorize_without_clock();
        REQUIRE(no_requests());
        REQUIRE(f.reported_errors().size() == 1);
        REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_connection_fail);
        auto m = f.make_msg(kChat, kHusband, "undatable");
        m->date_ = kServerTime;
        f.feed(std::move(m));
        REQUIRE(f.published().empty());
    }
    SECTION("null state ignored") {
        f.push_state(nullptr);
        f.settle();
        REQUIRE(no_requests());
    }
}

/* The QR link is network input on its way into another program's argument vector. The fake renderer counts calls:
   a well-formed link reaches it exactly once, every other link must be stopped before it. */
TEST_CASE("channel_tg: QR login link is validated before it reaches the renderer", "[channel_tg][auth][qr]") {
    int renderer_calls = 0;
    int renderer_rc = 0;
    std::string rendered_link;
    Fixture f{husband_config(), no_console(), [&](const std::string& link) {
                  ++renderer_calls;
                  rendered_link = link;
                  return renderer_rc;
              }};
    auto auth = [&](const std::string& link) {
        f.auth(td_api::make_object<td_api::authorizationStateWaitOtherDeviceConfirmation>(link));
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

/* The QR link is a bearer credential: whichever signed-in account opens it first owns the session. The renderer is
   the operator's channel (QR on the terminal, the plain link on stderr as its fallback); the log must only say that
   a QR is ready — never carry the token, which would persist it in the log file and in log shipping. */
TEST_CASE("channel_tg: the QR login link never reaches the log", "[channel_tg][auth][qr][secrets]") {
    LogCapture log;
    int renderer_rc = 0;
    Fixture f{husband_config(), no_console(), [&](const std::string&) -> int { return renderer_rc; }};
    const std::string token = "s3cr3tToken0123456789_-";

    SECTION("rendered QR") {
        f.auth(td_api::make_object<td_api::authorizationStateWaitOtherDeviceConfirmation>("tg://login?token=" + token));
        REQUIRE_FALSE(log.line_containing("QR ready").empty());
    }

    SECTION("renderer failure prints the link to stderr, not to the log") {
        renderer_rc = 1;
        f.auth(td_api::make_object<td_api::authorizationStateWaitOtherDeviceConfirmation>("tg://login?token=" + token));
        REQUIRE_FALSE(log.line_containing("QR renderer failed").empty());
    }

    REQUIRE(log.line_containing("QR ready").contains("Settings → Devices → Link Desktop Device"));
    for (const auto& line : log.lines()) {
        INFO("line: " << line);
        REQUIRE_FALSE(line.contains(token));
        REQUIRE_FALSE(line.contains("tg://login"));
    }
}

/* The login by code. The configured number goes where the QR request would go, and from there TDLib drives the
 * states: the code and the 2FA password are asked for through the input provider and sent as typed. Each login
 * request is answered the way TDLib answers it, so the success path is proved to leave the state machine alone. */
TEST_CASE("channel_tg: a configured phone number logs in by code and 2FA through the provider",
          "[channel_tg][auth][phone]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.phone = "+15551234567";
    Fixture f{config, [](ctg::AuthCredential kind, std::stop_token) -> std::optional<std::string> {
                  return kind == ctg::AuthCredential::code ? "12345" : "two words";
              }};

    f.auth(td_api::make_object<td_api::authorizationStateWaitPhoneNumber>());
    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::setAuthenticationPhoneNumber::ID});
    REQUIRE(f.td->with_request<td_api::setAuthenticationPhoneNumber>([](const td_api::setAuthenticationPhoneNumber& r) {
        return r.phone_number_ == "+15551234567" && r.settings_ != nullptr && !r.settings_->allow_flash_call_ &&
               !r.settings_->is_current_phone_number_;
    }));
    f.td->respond<td_api::setAuthenticationPhoneNumber>(td_api::make_object<td_api::ok>());

    f.push_state(td_api::make_object<td_api::authorizationStateWaitCode>());
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationCode::ID, kWait));
    f.td->respond<td_api::checkAuthenticationCode>(td_api::make_object<td_api::ok>());

    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait));
    f.td->respond<td_api::checkAuthenticationPassword>(td_api::make_object<td_api::ok>());

    f.auth(td_api::make_object<td_api::authorizationStateReady>());

    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::setAuthenticationPhoneNumber::ID,
                                                                   td_api::checkAuthenticationCode::ID,
                                                                   td_api::checkAuthenticationPassword::ID,
                                                                   td_api::getMe::ID, td_api::getContacts::ID});
    REQUIRE(f.td->with_request<td_api::checkAuthenticationCode>(
        [](const td_api::checkAuthenticationCode& r) { return r.code_ == "12345"; }));
    REQUIRE(f.td->with_request<td_api::checkAuthenticationPassword>(
        [](const td_api::checkAuthenticationPassword& r) { return r.password_ == "two words"; }));
    REQUIRE(f.telemetry->auth() == std::vector<bool>{true});
    REQUIRE(f.reported_errors().empty());
    /* The number is a secret like api_hash: the log says which login this is, never to whom. */
    REQUIRE_FALSE(log.line_containing(spdlog::level::info, "logging in with telegram.phone").empty());
    for (const auto& line : log.lines()) {
        INFO("line: " << line);
        REQUIRE_FALSE(line.contains("15551234567"));
    }
    std::scoped_lock lock(f.mutex);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::code, ctg::AuthCredential::password});
}

/* The choice is the setting, not what goes wrong: a number Telegram will not take is terminal with the operator
 * action, and no QR is requested behind the operator's back — in a container log nobody could scan it. */
TEST_CASE("channel_tg: a phone number Telegram rejects is terminal, names telegram.phone and never echoes the number",
          "[channel_tg][auth][phone][terminal]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.phone = "+15551234567";
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateWaitPhoneNumber>());
    f.td->respond<td_api::setAuthenticationPhoneNumber>(
        td_api::make_object<td_api::error>(400, "PHONE_NUMBER_INVALID"));
    REQUIRE(f.wait_for_errors(1));
    const auto err = f.reported_errors().at(0);
    REQUIRE(err.code == ErrorCode::channel_auth_fail);
    REQUIRE(err.message.contains("PHONE_NUMBER_INVALID"));
    REQUIRE(err.message.contains("telegram.phone"));
    f.settle();
    REQUIRE(f.count_sent(td_api::setAuthenticationPhoneNumber::ID) == 1);
    REQUIRE(f.count_sent(td_api::requestQrCodeAuthentication::ID) == 0);
    for (const auto& line : log.lines()) {
        INFO("line: " << line);
        REQUIRE_FALSE(line.contains("15551234567"));
    }
}

/* Every outbound refusal carries the trace, the chat and a stable code: the publisher of a command has no
   return value to read, so this line is the only answer it gets. Unauthorized is channel_auth_fail, distinct
   from a refused send (channel_send_fail) and from a limiter drop (channel_rate_limit). */
TEST_CASE("channel_tg: a command to an unauthorized channel is rejected with its trace and code",
          "[channel_tg][send][log]") {
    LogCapture logs;
    Fixture f;
    REQUIRE(f.telemetry->auth().empty());

    OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "x";
    f.send(std::move(m), "feedfacefeedface");
    const auto line = logs.line_containing("send rejected");
    REQUIRE(line.contains("trace_id=feedfacefeedface"));
    REQUIRE(line.contains(fmt::format("chat_id={}", kChat)));
    REQUIRE(line.contains("error_code=100 (channel_auth_fail)"));

    f.send_typing(kChat, "cafef00dcafef00d");
    const auto typing = logs.line_containing("send_typing rejected");
    REQUIRE(typing.contains("trace_id=cafef00dcafef00d"));
    REQUIRE(typing.contains(fmt::format("chat_id={}", kChat)));
    REQUIRE(typing.contains("error_code=100 (channel_auth_fail)"));

    REQUIRE(f.td->sent_function_ids().empty());
    REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::dropped});
}

/* The contacts back-off runs on the injected steady clock: the retry fires exactly when the test says time has
   passed, and not before — no wall-clock sleep anywhere in the case. */
TEST_CASE("channel_tg: a failed getContacts is retried on the injected clock with capped back-off",
          "[channel_tg][contacts]") {
    Fixture f;
    f.authorize();
    /* authorize() already sent the first getContacts; the fake answers it with the error below. */
    REQUIRE(f.count_sent(td_api::getContacts::ID) == 1);

    f.td->respond<td_api::getContacts>(td_api::make_object<td_api::error>(500, "network"));
    f.settle();

    /* Back-off is 2s after the first failure: not yet. */
    f.clock->advance(std::chrono::milliseconds{1999});
    f.settle();
    REQUIRE(f.count_sent(td_api::getContacts::ID) == 1);

    f.clock->advance(std::chrono::milliseconds{1});
    REQUIRE(f.td->wait_for_function(td_api::getContacts::ID, kWait, 2));
    f.settle();
    REQUIRE(f.count_sent(td_api::getContacts::ID) == 2);

    /* Second failure doubles the delay to 4s. */
    f.td->respond<td_api::getContacts>(td_api::make_object<td_api::error>(500, "network"));
    f.settle();
    f.clock->advance(std::chrono::milliseconds{3999});
    f.settle();
    REQUIRE(f.count_sent(td_api::getContacts::ID) == 2);
    f.clock->advance(std::chrono::milliseconds{1});
    REQUIRE(f.td->wait_for_function(td_api::getContacts::ID, kWait, 3));
}

/* Every accepted message carries a trace id from the injected source, so the id a reply is correlated by is the
   test's to pin. */
TEST_CASE("channel_tg: MessageReceivedEvent carries the trace id from the injected source", "[channel_tg][dispatch]") {
    Fixture f;
    f.authorize();

    f.feed(f.make_msg(kChat, kHusband, "trace me"));
    REQUIRE(f.published().size() == 1);
    /* testing::make_test_channel numbers ids from 1; authorisation itself publishes nothing. */
    REQUIRE(f.published().at(0).trace_id == "0000000000000001");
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

TEST_CASE("channel_tg: an accepted message is marked read with viewMessages", "[channel_tg][dispatch]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.td->clear_sent(); /* the receipt is the only request this path makes */
    f.feed(f.make_msg(kChat, kFriend, "hello"));

    REQUIRE(f.published().size() == 1);
    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::viewMessages::ID});
    REQUIRE(f.td->with_request<td_api::viewMessages>([&](const td_api::viewMessages& v) {
        return v.chat_id_ == kChat &&
               v.message_ids_ == std::vector<std::int64_t>{f.published().at(0).message.message_id} && v.force_read_;
    }));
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

TEST_CASE("channel_tg: inbound messages are counted accepted or filtered", "[channel_tg][telemetry]") {
    Fixture f;
    f.load_contacts({kFriend});
    f.feed(f.make_msg(kChat, kFriend, "hello"));      /* accepted */
    f.feed(f.make_msg(kChat, 999, "stranger"));       /* allowlist */
    f.feed(f.make_msg(kChat, kFriend, ""));           /* empty text */
    f.feed(f.make_msg(kChat, kFriend, "mine", true)); /* own echo: not inbound traffic */
    REQUIRE(f.telemetry->received() ==
            std::vector<ReceiveStatus>{ReceiveStatus::accepted, ReceiveStatus::filtered, ReceiveStatus::filtered});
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

TEST_CASE("channel_tg: WaitCode asks the provider and sends checkAuthenticationCode", "[channel_tg][auth][prompt]") {
    Fixture f{TelegramConfig{},
              [](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> { return "12345"; }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitCode>());

    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationCode::ID, kWait));
    REQUIRE(f.td->with_request<td_api::checkAuthenticationCode>(
        [](const td_api::checkAuthenticationCode& r) { return r.code_ == "12345"; }));
    std::scoped_lock lock(f.mutex);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::code});
}

TEST_CASE("channel_tg: WaitPassword sends the whole line, spaces included", "[channel_tg][auth][prompt]") {
    Fixture f{TelegramConfig{},
              [](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> { return "two words and more"; }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());

    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait));
    REQUIRE(f.td->with_request<td_api::checkAuthenticationPassword>(
        [](const td_api::checkAuthenticationPassword& r) { return r.password_ == "two words and more"; }));
    std::scoped_lock lock(f.mutex);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::password});
}

TEST_CASE("channel_tg: unavailable credential input is a terminal auth failure", "[channel_tg][auth][prompt]") {
    Fixture f{TelegramConfig{}, no_console()};
    f.authorize();
    f.td->clear_sent();
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());

    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    REQUIRE_FALSE(f.reported_errors().at(0).message.empty());
    REQUIRE(f.td->sent_function_ids().empty());
    f.channel->stop().wait();
    /* Authorized by the Ready state, de-authorized by the failed prompt, reported again by the loop's exit. */
    REQUIRE(f.telemetry->auth() == std::vector<bool>{true, false, false});
}

TEST_CASE("channel_tg: a throwing provider fails closed instead of terminating", "[channel_tg][auth][prompt]") {
    Fixture f{TelegramConfig{}, [](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> {
                  throw std::runtime_error("console exploded");
              }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitCode>());

    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    REQUIRE(f.td->sent_function_ids().empty());
}

/* TDLib answers a wrong credential with an error and stays in the state; only the channel's re-prompt keeps login
   moving. The fake answers the oldest unanswered request, so each round is one respond() call. */
TEST_CASE("channel_tg: a rejected password is asked again until it is accepted", "[channel_tg][auth][prompt]") {
    int entries = 0;
    Fixture f{TelegramConfig{}, [&entries](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> {
                  return ++entries == 1 ? "wrong" : "right";
              }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait));
    f.td->respond<td_api::checkAuthenticationPassword>(
        td_api::make_object<td_api::error>(400, "PASSWORD_HASH_INVALID"));
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait, 2));
    f.td->respond<td_api::checkAuthenticationPassword>(td_api::make_object<td_api::ok>());
    f.auth(td_api::make_object<td_api::authorizationStateReady>());

    REQUIRE(f.telemetry->auth() == std::vector<bool>{true});
    REQUIRE(f.reported_errors().empty());
    REQUIRE(f.td->with_request<td_api::checkAuthenticationPassword>(
        [](const td_api::checkAuthenticationPassword& r) { return r.password_ == "wrong"; }));
    std::scoped_lock lock(f.mutex);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::password, ctg::AuthCredential::password});
}

TEST_CASE("channel_tg: the attempt limit ends the session", "[channel_tg][auth][prompt][terminal]") {
    TelegramConfig config;
    config.auth_max_attempts = 2;
    Fixture f{config, [](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> { return "wrong"; }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());
    for (int attempt = 1; attempt <= 2; ++attempt) {
        REQUIRE(
            f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait, static_cast<std::size_t>(attempt)));
        f.td->respond<td_api::checkAuthenticationPassword>(
            td_api::make_object<td_api::error>(400, "PASSWORD_HASH_INVALID"));
    }

    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    f.settle();
    REQUIRE(f.count_sent(td_api::checkAuthenticationPassword::ID) == 2);
    REQUIRE_FALSE(f.wait_for_asked(3, std::chrono::milliseconds{100})); /* nothing is asked after the limit */
}

/* Only a mistyped credential is worth another entry: the same code would be rejected again, so the operator
   restarts for a new one instead of a prompt that cannot succeed. */
TEST_CASE("channel_tg: an expired code is terminal, not asked again", "[channel_tg][auth][prompt][terminal]") {
    Fixture f{TelegramConfig{},
              [](ctg::AuthCredential, std::stop_token) -> std::optional<std::string> { return "12345"; }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitCode>());
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationCode::ID, kWait));
    f.td->respond<td_api::checkAuthenticationCode>(td_api::make_object<td_api::error>(400, "PHONE_CODE_EXPIRED"));

    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    f.settle();
    REQUIRE(f.count_sent(td_api::checkAuthenticationCode::ID) == 1);
    REQUIRE_FALSE(f.wait_for_asked(2, std::chrono::milliseconds{100}));
}

TEST_CASE("channel_tg: a rejected setTdlibParameters is terminal", "[channel_tg][auth][terminal]") {
    Fixture f;
    f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
    f.td->respond<td_api::setTdlibParameters>(td_api::make_object<td_api::error>(
        400, "Valid api_id must be provided. Can be obtained at https://my.telegram.org"));
    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    REQUIRE_FALSE(
        f.reported_errors().at(0).message.contains("tdlib_db_key")); /* the credentials remedy, not the key's */
    f.settle();
    /* The parameters come from config.json: sending them again could only fail the same way. */
    REQUIRE(f.count_sent(td_api::setTdlibParameters::ID) == 1);
    REQUIRE(f.telemetry->auth() == std::vector<bool>{false});
}

/* The session database key: hex in config.json, bytes to TDLib, never a log line. TDLib stretches a key with two
   PBKDF2 rounds only, so the README asks for `openssl rand -hex 32`. */
constexpr const char* kDbKeyHex = "0a1b2c3d4e5f60718293a4b5c6d7e8f9";
constexpr std::string_view kDbKeyBytes = "\x0a\x1b\x2c\x3d\x4e\x5f\x60\x71\x82\x93\xa4\xb5\xc6\xd7\xe8\xf9";

TEST_CASE("channel_tg: a configured tdlib_db_key reaches setTdlibParameters as bytes and never the log",
          "[channel_tg][auth][dbkey]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.tdlib_db_key = kDbKeyHex;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
    REQUIRE(f.td->with_request<td_api::setTdlibParameters>(
        [](const td_api::setTdlibParameters& p) { return p.database_encryption_key_ == kDbKeyBytes; }));
    REQUIRE_FALSE(log.line_containing("tdlib session database encrypted (16-byte key)").empty());
    for (const auto& line : log.lines())
        REQUIRE_FALSE(line.contains(kDbKeyHex));
}

TEST_CASE("channel_tg: without tdlib_db_key the session goes to TDLib unencrypted and the start says so",
          "[channel_tg][auth][dbkey]") {
    LogCapture log;
    Fixture f;
    f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
    REQUIRE(f.td->with_request<td_api::setTdlibParameters>(
        [](const td_api::setTdlibParameters& p) { return p.database_encryption_key_.empty(); }));
    const auto line = log.line_containing(spdlog::level::warn, "telegram.tdlib_db_key is empty");
    INFO(line);
    REQUIRE(line.contains(f.db_path.string()));
}

/* TDLib never re-keys a session: one made under another key (or none, which is TDLib's published default key)
   answers setTdlibParameters with 401, and the operator has to be told what to do about it. */
TEST_CASE("channel_tg: a session made under another key is terminal and names the migration",
          "[channel_tg][auth][dbkey]") {
    Fixture f;
    f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
    f.td->respond<td_api::setTdlibParameters>(td_api::make_object<td_api::error>(401, "Wrong database encryption key"));
    REQUIRE(f.wait_for_errors(1));
    const auto err = f.reported_errors().at(0);
    REQUIRE(err.code == ErrorCode::channel_auth_fail);
    REQUIRE(err.message.contains("Wrong database encryption key"));
    REQUIRE(err.message.contains("telegram.tdlib_db_key"));
    REQUIRE(err.message.contains(f.db_path.string()));
    REQUIRE(err.message.contains("move the directory aside"));
}

namespace {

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

} // namespace

TEST_CASE("channel_tg: stop() during a pending prompt is bounded and not an error", "[channel_tg][auth][prompt]") {
    BlockingProvider provider;
    Fixture f{TelegramConfig{}, [&provider](ctg::AuthCredential k, std::stop_token s) { return provider(k, s); }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());
    REQUIRE(f.wait_for_asked(1)); /* the provider is now blocked */

    const auto started = std::chrono::steady_clock::now();
    f.channel->stop().wait();
    const auto elapsed = std::chrono::steady_clock::now() - started;

    REQUIRE(elapsed < kWait);
    REQUIRE(provider.stop_seen);
    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::close::ID});
    REQUIRE(f.reported_errors().empty()); /* voluntary shutdown: no terminal event */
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
