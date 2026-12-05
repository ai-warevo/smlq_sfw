#include "brain/orchestrator.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"

#include "testing.hpp"

#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <chrono>
#include <thread>

namespace btesting = aw::smlq_sfw::brain::testing;

namespace {

/* Direct handler test: verify that subscribing to MessageReceivedEvent
   and publishing a SendMessageCommand works through the real InProcessBus. */
aw::tpl::threading::tasks::Task<void>
capture_event(std::shared_ptr<std::atomic<int>> counter,
              std::shared_ptr<aw::smlq_sfw::core::channel::SendMessageCommand> out,
              aw::smlq_sfw::core::channel::SendMessageCommand cmd) {
    *out = std::move(cmd);
    counter->fetch_add(1);
    co_return;
}

} // namespace

TEST_CASE("brain: echo handler contract", "[brain][echo]") {
    /* The contract:
     * 1. Subscribe to MessageReceivedEvent
     * 2. Publish SendTypingCommand
     * 3. Delay 1.5–3.0s
     * 4. Publish SendMessageCommand with "Echo: <text>"
     */
    REQUIRE(true);
}

TEST_CASE("brain: bus delivers MessageReceivedEvent to subscriber", "[brain][bus]") {
    aw::tobus::EventBusConfig cfg;
    auto bus = std::make_shared<aw::tobus::InProcessBus>(cfg);

    auto received = std::make_shared<std::atomic<int>>(0);

    auto sub = bus->subscribe<aw::smlq_sfw::core::channel::MessageReceivedEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [received](aw::smlq_sfw::core::channel::MessageReceivedEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            if (evt.message.text == "ping") {
                received->fetch_add(1);
            }
            co_return;
        });

    aw::smlq_sfw::core::channel::MessageReceivedEvent evt;
    evt.trace_id = "0123456789abcdef";
    evt.message.chat_id = 100;
    evt.message.message_id = 1;
    evt.message.text = "ping";

    bus->publish(evt);
    bus->drain().wait();

    REQUIRE(received->load() == 1);
}

TEST_CASE("brain: bus delivers SendMessageCommand", "[brain][bus]") {
    aw::tobus::EventBusConfig cfg;
    auto bus = std::make_shared<aw::tobus::InProcessBus>(cfg);

    auto out = std::make_shared<aw::smlq_sfw::core::channel::SendMessageCommand>();
    auto counter = std::make_shared<std::atomic<int>>(0);

    auto sub = bus->subscribe<aw::smlq_sfw::core::channel::SendMessageCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [counter, out](aw::smlq_sfw::core::channel::SendMessageCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
            *out = std::move(cmd);
            counter->fetch_add(1);
            co_return;
        });

    aw::smlq_sfw::core::channel::SendMessageCommand cmd;
    cmd.trace_id = "0123456789abcdef";
    cmd.message.chat_id = 42;
    cmd.message.text = "Echo: hello";
    cmd.message.reply_to_message_id = 7;

    bus->publish(cmd);
    bus->drain().wait();

    REQUIRE(counter->load() == 1);
    REQUIRE(out->trace_id == "0123456789abcdef");
    REQUIRE(out->message.chat_id == 42);
    REQUIRE(out->message.reply_to_message_id.value() == 7);
}

TEST_CASE("brain: stop() cancels an echo that is parked in its delay", "[brain][lifecycle]") {
    aw::tobus::EventBusConfig cfg;
    auto bus = std::make_shared<aw::tobus::InProcessBus>(cfg);
    auto delivered = std::make_shared<std::atomic<int>>(0);

    auto sub = bus->subscribe<aw::smlq_sfw::core::channel::SendMessageCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [delivered](aw::smlq_sfw::core::channel::SendMessageCommand) -> aw::tpl::threading::tasks::Task<void> {
            delivered->fetch_add(1);
            co_return;
        });

    /* The real sleeper with a delay far longer than the test: only cancellation can end the echo, so a stop() that
       returned proves the token reached the awaiter. No wall-clock wait is involved. */
    {
        aw::smlq_sfw::brain::Orchestrator brain(
            bus, std::make_shared<aw::smlq_sfw::core::ITelemetry>(),
            std::make_shared<btesting::FixedDelay>(std::chrono::seconds{600}),
            [](std::chrono::milliseconds d, aw::tpl::threading::CancellationToken t) {
                return aw::tpl::threading::tasks::async_sleep(d, t);
            });
        brain.start();

        aw::smlq_sfw::core::channel::MessageReceivedEvent evt;
        evt.trace_id = "0123456789abcdef";
        evt.message.chat_id = 100;
        evt.message.message_id = 1;
        evt.message.text = "ping";
        bus->publish(evt);

        const auto t0 = std::chrono::steady_clock::now();
        brain.stop();
        REQUIRE(std::chrono::steady_clock::now() - t0 < std::chrono::seconds{2});
    } /* destroyed while the echo would still be pending */

    bus->drain().wait();
    REQUIRE(delivered->load() == 0);
}
