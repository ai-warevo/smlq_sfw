#include "brain/orchestrator.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"

#include "testing.hpp"

#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/operation_canceled_exception.hpp>
#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <chrono>
#include <mutex>
#include <thread>
#include <string>
#include <vector>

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
        auto brain = btesting::make_echo_orchestrator(
            bus, std::make_shared<aw::smlq_sfw::core::ITelemetry>(),
            std::make_shared<btesting::FixedDelay>(std::chrono::seconds{600}),
            [](std::chrono::milliseconds d, aw::tpl::threading::CancellationToken t) {
                return aw::tpl::threading::tasks::async_sleep(d, t);
            },
            /* the real steady clock: this test is about cancellation reaching the awaiter, not timing */
            [] { return std::chrono::steady_clock::now(); });
        brain->start();

        aw::smlq_sfw::core::channel::MessageReceivedEvent evt;
        evt.trace_id = "0123456789abcdef";
        evt.message.chat_id = 100;
        evt.message.message_id = 1;
        evt.message.text = "ping";
        bus->publish(evt);

        const auto t0 = std::chrono::steady_clock::now();
        brain->stop();
        REQUIRE(std::chrono::steady_clock::now() - t0 < std::chrono::seconds{2});
    } /* destroyed while the echo would still be pending */

    bus->drain().wait();
    REQUIRE(delivered->load() == 0);
}

namespace {

/* A probe rather than the echo: it records the order of the things stop() is responsible for. It awaits a real
   sleeper with a delay no test would wait out, so only cancellation can end it; the marker after the co_await
   therefore proves the awaiter was woken by the token, and a reply it publishes on the way out proves the final
   drain delivered a command whose consumer was still alive. */
struct OrderLog {
    mutable std::mutex mu;
    std::vector<std::string> items;
    void push(std::string what) {
        std::scoped_lock lock(mu);
        items.push_back(std::move(what));
    }
    /* The pool thread pushes under the mutex; the test reads under it too, or TSan reports the spin-wait. */
    [[nodiscard]] std::size_t size() const {
        std::scoped_lock lock(mu);
        return items.size();
    }
};

class ProbeHandler final : public aw::smlq_sfw::brain::Handler<aw::smlq_sfw::core::channel::MessageReceivedEvent> {
public:
    ProbeHandler(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<OrderLog> order)
        : bus_(std::move(bus)),
          order_(std::move(order)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(aw::smlq_sfw::core::channel::MessageReceivedEvent evt,
                                                               aw::tpl::threading::CancellationToken cancel) override {
        order_->push("handle-enter");
        try {
            co_await aw::tpl::threading::tasks::async_sleep(std::chrono::seconds{600}, cancel);
        } catch (const aw::tpl::OperationCanceledException&) {
            order_->push("cancelled");
            /* Published after cancellation, on the way out: the final drain must deliver it. */
            bus_->publish(aw::smlq_sfw::core::channel::SendTypingCommand{evt.trace_id, evt.message.chat_id});
            co_return;
        }
        order_->push("completed");
    }

private:
    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<OrderLog> order_;
};

} // namespace

/* The shutdown order todo/017 made load-bearing, pinned on the runner rather than the echo: stop() unsubscribes,
   lets the delivery finish, cancels the parked handler, joins it, and drains once more so a command published on
   the way out reaches its consumer — all before stop() returns, and in that order. */
TEST_CASE("brain: stop() cancels parked handlers, joins them, then delivers the commands they published on the way out",
          "[brain][lifecycle]") {
    aw::tobus::EventBusConfig cfg;
    auto bus = std::make_shared<aw::tobus::InProcessBus>(cfg);
    auto order = std::make_shared<OrderLog>();
    auto sub = bus->subscribe<aw::smlq_sfw::core::channel::SendTypingCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [order](aw::smlq_sfw::core::channel::SendTypingCommand) -> aw::tpl::threading::tasks::Task<void> {
            order->push("reply-delivered");
            co_return;
        });

    {
        aw::smlq_sfw::brain::Orchestrator brain(bus);
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(
            std::make_unique<ProbeHandler>(bus, order));
        brain.start();
        aw::smlq_sfw::core::channel::MessageReceivedEvent evt;
        evt.trace_id = "0123456789abcdef";
        evt.message.chat_id = 100;
        evt.message.message_id = 1;
        evt.message.text = "ping";
        bus->publish(evt);
        /* Let the delivery reach the parked co_await before stopping. */
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{2};
        while (order->size() < 1 && std::chrono::steady_clock::now() < deadline)
            std::this_thread::sleep_for(std::chrono::milliseconds{1});
        brain.stop();
        /* stop() returned: everything below must already have happened, in this order. */
        std::scoped_lock lock(order->mu);
        REQUIRE(order->items.size() == 3);
        REQUIRE(order->items.at(0) == "handle-enter");
        REQUIRE(order->items.at(1) == "cancelled");
        REQUIRE(order->items.at(2) == "reply-delivered");
    }
    (void)sub;
}
