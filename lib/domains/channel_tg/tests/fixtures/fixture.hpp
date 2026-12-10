/** @file fixture.hpp The shared Fixture that drives a started channel through the fake client — test support, never
    public */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef CHANNEL_TG_TESTS_FIXTURES_FIXTURE_HPP
#define CHANNEL_TG_TESTS_FIXTURES_FIXTURE_HPP

#include "core/channel/ichannel.hpp"
#include "core/trace_id.hpp"
#include "fakes/channel.hpp"
#include "fakes/clock.hpp"
#include "fakes/log_capture.hpp"
#include "fakes/td_client.hpp"
#include "fixtures/common.hpp"
#include "fixtures/tdlib.hpp"
#include "fixtures/telemetry.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tobus/subscription.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <ranges>
#include <stop_token>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace channel_tg_test {

namespace testing = aw::smlq_sfw::channel_tg::testing;

/* Captures what the channel logs for one test (fakes/log_capture.hpp). Declare it before the Fixture, so the channel
    is stopped before the sink goes away. */
using aw::smlq_sfw::core::MessageId;
using aw::smlq_sfw::core::channel::SetReactionCommand;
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
    /* The read side of the same session: kept here, so a query test drives the channel's own queries. */
    std::shared_ptr<aw::smlq_sfw::core::channel::IChannelQueries> queries;
    std::optional<aw::tobus::Subscription> message_sub;
    std::optional<aw::tobus::Subscription> error_sub;
    /* Bus handlers run concurrently on the pool, so these are guarded and read back as copies. */
    std::vector<MessageReceivedEvent> got_;
    std::vector<ChannelErrorEvent> errors_;
    std::vector<ctg::AuthCredential> asked;
    bool is_authorized = false;
    /* mutable: the numbering is handed out by make_msg / make_voice_msg, which a test may call on a const fixture. */
    mutable std::int64_t next_id = 1000;
    /* Telegram's own file numbering, handed out by make_voice_msg so two notes are two files. */
    mutable std::int32_t next_file_id = 7000;
    std::mutex mutex;
    std::condition_variable cv;

    explicit Fixture(
        TelegramConfig config = husband_config(), ctg::auth_input_fn provider = no_console(),
        ctg::qr_renderer_fn qr_renderer = [](const std::string&) -> int { return 0; }, bool keep_start_traffic = false,
        std::chrono::milliseconds shutdown_step_timeout = std::chrono::milliseconds{0},
        std::shared_ptr<aw::tobus::IEventBus> custom_bus = {}, core::MediaConfig media = {})
        : bus(custom_bus ? std::move(custom_bus) : std::make_shared<aw::tobus::InProcessBus>()) {
        config.tdlib_db_path = db_path.string();
        auto parts = testing::make_test_channel(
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
            core::make_trace_id_fn(std::make_shared<testing::LockedTraceIdSource>()), shutdown_step_timeout, media);
        channel = std::move(parts.channel);
        queries = std::move(parts.queries);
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

    /* The same session with a media section: `hearing_config()` turns the voice branch on, the default keeps it off. */
    explicit Fixture(const core::MediaConfig& media, TelegramConfig config = husband_config())
        : Fixture(
              std::move(config), no_console(), [](const std::string&) -> int { return 0; }, false,
              std::chrono::milliseconds{0}, {}, media) {}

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
    /* mutable: a helper a test calls on a const fixture announces its chat there. */
    mutable std::unordered_set<std::int64_t> announced_chats;

    void know_chat(std::int64_t chat, td_api::object_ptr<td_api::ChatType> type) const {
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

    /* A voice note: what TDLib hands over for messageVoiceNote — Telegram's file handle, its stable id and the two
       numbers the caps are checked against. `message_id` comes from the fixture's own counter like any other message. */
    td_api::object_ptr<td_api::message> make_voice_msg(std::int64_t chat, std::int64_t sender, std::uint64_t size,
                                                       std::int32_t duration, bool announce_chat = true) const {
        if (announce_chat && !announced_chats.contains(chat)) {
            know_chat(chat, td_api::make_object<td_api::chatTypePrivate>());
        }
        auto file = td_api::make_object<td_api::file>();
        file->id_ = next_file_id++;
        file->size_ = static_cast<std::int64_t>(size);
        file->expected_size_ = file->size_;
        file->remote_ = td_api::make_object<td_api::remoteFile>(fmt::format("remote-{}", file->id_),
                                                                fmt::format("unique-{}", file->id_), false, true,
                                                                static_cast<std::int64_t>(size));
        auto voice = td_api::make_object<td_api::voiceNote>();
        voice->duration_ = duration;
        voice->mime_type_ = "audio/ogg";
        voice->voice_ = std::move(file);
        auto content = td_api::make_object<td_api::messageVoiceNote>();
        content->voice_note_ = std::move(voice);
        content->caption_ = td_api::make_object<td_api::formattedText>();

        auto m = td_api::make_object<td_api::message>();
        m->id_ = next_id++;
        m->chat_id_ = chat;
        m->date_ = kServerTime;
        m->sender_id_ = td_api::make_object<td_api::messageSenderUser>(sender);
        m->content_ = std::move(content);
        return m;
    }

    /* A voice note delivered and settled: the test reads what the filter did with it from the counters and the log. */
    void feed_voice(std::int64_t sender, std::uint64_t size, std::int32_t duration) const {
        td->push_update(td_api::make_object<td_api::updateNewMessage>(make_voice_msg(kChat, sender, size, duration)));
        settle();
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

    /* The one state-changing command a tool publishes: a reaction on a message of a chat. */
    void react(ChatId chat, MessageId message_id, std::string emoji, TraceId trace = "0123456789abcdef") const {
        SetReactionCommand cmd;
        cmd.trace_id = std::move(trace);
        cmd.chat_id = chat;
        cmd.message_id = message_id;
        cmd.emoji = std::move(emoji);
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

#endif // CHANNEL_TG_TESTS_FIXTURES_FIXTURE_HPP
