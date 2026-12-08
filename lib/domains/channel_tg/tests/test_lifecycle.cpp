/** @file test_lifecycle.cpp start/stop races, the ordered shutdown, its bounded steps, terminal events, the
    receive boundary */

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/trace_id.hpp"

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
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>

namespace td_api = td::td_api;
namespace ctg = aw::smlq_sfw::channel_tg;
namespace testing = aw::smlq_sfw::channel_tg::testing;
using aw::smlq_sfw::core::ErrorCode;
using aw::smlq_sfw::core::ReceiveStatus;
using aw::smlq_sfw::core::SendStatus;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::TraceId;
using aw::smlq_sfw::core::channel::MessageReceivedEvent;
using aw::smlq_sfw::core::channel::OutgoingMessage;
using aw::smlq_sfw::core::channel::SendMessageCommand;

namespace {

/* The fixture's names, as declarations: the lint forbids a using-directive and the header's namespace keeps them
   out of every other includer. */
using channel_tg_test::Fixture;
using channel_tg_test::husband_config;
using channel_tg_test::kChat;
using channel_tg_test::kFriend;
using channel_tg_test::kHusband;
using channel_tg_test::kSelf;
using channel_tg_test::kWait;
using channel_tg_test::LogCapture;
using channel_tg_test::make_user;
using channel_tg_test::no_console;
using channel_tg_test::receive_limit_config;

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
TEST_CASE("channel_tg: stop_accepting() ends inbound traffic and keeps the command path",
          "[channel_tg][lifecycle][RULE-CHAT-11]") {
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

/* A channel that is never started: the directory is only touched by start(). */
TelegramConfig lifecycle_config(const char* name) {
    TelegramConfig cfg;
    cfg.tdlib_db_path = (std::filesystem::temp_directory_path() / name).string();
    std::filesystem::remove_all(cfg.tdlib_db_path);
    return cfg;
}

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

} // namespace
