/** @file test_shutdown_race.cpp stop() against work that is still running: a delivery in flight, a second concurrent
    call, a destroy after both, a TDLib close racing the stop, and a send whose outcome arrived without its message */

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <string>
#include <thread>

namespace td_api = td::td_api;
namespace ctg = aw::smlq_sfw::channel_tg;
namespace core = aw::smlq_sfw::core;
namespace testing = aw::smlq_sfw::channel_tg::testing;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::channel::OutgoingMessage;
using aw::smlq_sfw::core::channel::SendMessageCommand;

namespace {

/* The fixture's names, as declarations: the lint forbids a using-directive and the header's namespace keeps them
   out of every other includer. */
using channel_tg_test::Fixture;
using channel_tg_test::husband_config;
using channel_tg_test::kChat;
using channel_tg_test::kSelf;
using channel_tg_test::kWait;
using channel_tg_test::LogCapture;
using channel_tg_test::no_console;
using channel_tg_test::StartGate;

/* A channel that is never started by the fixture: the directory is only touched by start(). */
TelegramConfig shutdown_config(const char* name) {
    TelegramConfig cfg = husband_config();
    cfg.tdlib_db_path = (std::filesystem::temp_directory_path() / name).string();
    std::filesystem::remove_all(cfg.tdlib_db_path);
    return cfg;
}

/* A command delivery that was already spawned when stop() cancelled the subscriptions still runs. It takes its own
   snapshot of the client, so the teardown may drop the channel's while the send is in flight: the client stays alive
   until the send returns, and no thread reads the member while another resets it — which is what TSan checks. */
TEST_CASE("channel_tg: a command delivery in flight across stop() does not race the client's destruction",
          "[channel_tg][lifecycle][send]") {
    Fixture f;
    f.authorize();
    f.td->clear_sent();
    /* The client holds the send, which is as delayed as a delivery gets. */
    f.td->hold_sends(td_api::sendMessage::ID);
    f.bus->publish(SendMessageCommand{"0123456789abcdef", OutgoingMessage{.chat_id = kChat,
                                                                          .text = "in flight",
                                                                          .reply_to_message_id = std::nullopt,
                                                                          .attachments = {}}});
    REQUIRE(f.td->wait_send_held(kWait));

    const auto stopped = std::async(std::launch::async, [&]() { f.channel->stop().wait(); });
    REQUIRE(stopped.wait_for(kWait) == std::future_status::ready);
    REQUIRE(f.count_sent(td_api::close::ID) == 1);

    /* The teardown is over while the delivery is still inside the send: letting it finish must be safe, because its
       snapshot is what keeps the client it sends to alive. */
    f.td->release_held_sends();
    REQUIRE(f.td->wait_for_function(td_api::sendMessage::ID, kWait));
    f.bus->drain().wait();
}

/* The orderly event and the last teardown line are what the teardown owes the rest of the process, and the lifecycle
   is told only after them: a second concurrent stop() waits on the condition variable for the whole of it instead of
   returning into a channel still tearing itself down. */
TEST_CASE("channel_tg: a second concurrent stop() waits for the whole teardown", "[channel_tg][lifecycle]") {
    LogCapture logs;
    /* The refusing bus publishes on the publisher's thread and can be held between the teardown and its subscribers,
       which is where the lifecycle used to be told too early. InProcessBus would deliver on its pool and return. */
    auto bus = std::make_shared<testing::RefusingBus>();
    Fixture f{husband_config(),
              no_console(),
              [](const std::string&) -> int { return 0; },
              false,
              std::chrono::milliseconds{0},
              bus};
    f.authorize();
    bus->hold_publish<core::channel::ChannelStoppedEvent>();

    std::atomic<int> returns{0};
    std::thread first([&] {
        f.channel->stop().wait();
        ++returns;
    });
    REQUIRE(bus->wait_publish_held(kWait));
    /* Held inside the publish: everything the teardown had to do is done. */
    REQUIRE_FALSE(logs.line_containing(spdlog::level::info, "TDLib client destroyed").empty());

    std::thread second([&] {
        f.channel->stop().wait();
        ++returns;
    });
    /* Negative check, so the wait cannot cause a false failure: the lifecycle is told last, so the second call is still
       waiting for the publish to finish — the first has not even returned yet. */
    std::this_thread::sleep_for(std::chrono::milliseconds{100});
    REQUIRE(returns.load() == 0);

    bus->release_publish();
    first.join();
    second.join();

    REQUIRE(returns.load() == 2);
    REQUIRE_FALSE(logs.line_containing(spdlog::level::warn, "stop() ignored — channel is already stopped").empty());
}

/* After both concurrent calls returned, the channel owns nothing a destructor would have to close. */
TEST_CASE("channel_tg: a channel destroyed after two concurrent stop() calls owns no client",
          "[channel_tg][lifecycle]") {
    LogCapture logs;
    const auto cfg = shutdown_config("smlq_channel_tg_two_stops_test");
    const auto db_path = std::filesystem::path{cfg.tdlib_db_path};
    auto fake = std::make_shared<testing::FakeTdClient>();
    auto parts = testing::make_test_channel(
        std::make_shared<aw::tobus::InProcessBus>(), cfg, std::make_shared<aw::smlq_sfw::core::ITelemetry>(),
        [](const std::string&) -> int { return 0; }, no_console(),
        [fake]() -> std::shared_ptr<ctg::ITdClient> { return fake; });
    auto& channel = parts.channel;
    channel->start().wait();

    std::thread first([&] { channel->stop().wait(); });
    std::thread second([&] { channel->stop().wait(); });
    first.join();
    second.join();
    channel.reset();

    /* The destructor found nothing to close, whatever order the two calls took, and TDLib was closed exactly once. */
    REQUIRE(logs.line_containing(spdlog::level::warn, "stop() was never called").empty());
    REQUIRE(std::ranges::count(fake->sent_function_ids(), td_api::close::ID) == 1);
    std::filesystem::remove_all(db_path);
}

/* An outcome update without its message names no chat, so the provisional id alone identifies the send: the entry is
   freed with it instead of counting as a pending send that the next stop() waits its first budget for. */
TEST_CASE("channel_tg: an outcome without its message frees the send it settles", "[channel_tg][lifecycle][send]") {
    LogCapture logs;
    const auto budget = std::chrono::seconds{5};
    Fixture f{husband_config(), no_console(), [](const std::string&) -> int { return 0; }, false, budget};
    f.authorize();
    f.send_x();

    auto provisional = f.make_msg(kChat, kSelf, "x", true);
    provisional->id_ = -1;
    f.td->respond<td_api::sendMessage>(std::move(provisional));
    f.settle();
    f.td->push_update(td_api::make_object<td_api::updateMessageSendFailed>(
        nullptr, -1, td_api::make_object<td_api::error>(400, "gone")));
    f.settle();
    REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "message send failed").empty());

    const auto stopped = std::async(std::launch::async, [&]() { f.channel->stop().wait(); });
    const auto ready = stopped.wait_for(kWait) == std::future_status::ready;
    /* Unblocks a regression so the suite fails instead of hanging on a frozen clock. */
    f.clock->advance(budget);
    REQUIRE(ready);
    REQUIRE(logs.line_containing(spdlog::level::info, "send(s) pending").empty());
    REQUIRE(f.count_sent(td_api::close::ID) == 1);
}

/* A TDLib close that arrives as the stop begins is the consequence of the stop, not a failure: reporting it would
   turn a SIGTERM shutdown into a non-zero exit. stop() knows from its first line that the shutdown is on purpose,
   which is what covers the window before it clears the inbound flag — the window a start() in flight holds open. */
TEST_CASE("channel_tg: a TDLib close that races a voluntary stop() publishes no terminal event",
          "[channel_tg][lifecycle][terminal]") {
    StartGate gate;
    const auto cfg = shutdown_config("smlq_channel_tg_close_race_test");
    const auto db_path = std::filesystem::path{cfg.tdlib_db_path};
    auto fake = std::make_shared<testing::FakeTdClient>();
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    std::atomic<int> errors{0};
    auto sub = bus->subscribe<core::channel::ChannelErrorEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [&errors](core::channel::ChannelErrorEvent) -> aw::tpl::threading::tasks::Task<void> {
            ++errors;
            co_return;
        });
    auto parts = testing::make_test_channel(
        bus, cfg, std::make_shared<aw::smlq_sfw::core::ITelemetry>(), [](const std::string&) -> int { return 0; },
        no_console(),
        [&gate, fake]() -> std::shared_ptr<ctg::ITdClient> {
            gate.hold();
            return fake;
        });
    auto& channel = parts.channel;

    std::thread starter([&] { channel->start().wait(); });
    gate.wait_entered(); /* the lifecycle is `starting` and stop() is about to wait for it */
    std::thread stopper([&] { channel->stop().wait(); });
    /* The stop is in flight and parked in its wait; TDLib reports its close meanwhile. */
    std::this_thread::sleep_for(std::chrono::milliseconds{100});
    fake->push_update(
        td_api::make_object<td_api::updateAuthorizationState>(td_api::make_object<td_api::authorizationStateClosed>()));
    gate.release();
    starter.join();
    stopper.join();

    REQUIRE(errors.load() == 0);
    std::filesystem::remove_all(db_path);
}

} // namespace
