/** @file test_orchestrator.cpp the runner's lifecycle: delivery, cancellation, the ordered stop() */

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
#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace btesting = aw::smlq_sfw::brain::testing;

TEST_CASE("brain: stop() cancels an echo that is parked in its delay", "[brain][lifecycle]") {
    aw::tobus::EventBusConfig cfg;
    auto bus = std::make_shared<aw::tobus::InProcessBus>(cfg);
    auto delivered = std::make_shared<std::atomic<int>>(0);

    auto sub = bus->subscribe<aw::smlq_sfw::core::channel::SendMessageCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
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
class ProbeHandler final : public aw::smlq_sfw::brain::Handler<aw::smlq_sfw::core::channel::MessageReceivedEvent> {
public:
    ProbeHandler(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<btesting::OrderLog> order)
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
    std::shared_ptr<btesting::OrderLog> order_;
};

} // namespace

/* The shutdown order todo/017 made load-bearing, pinned on the runner rather than the echo: stop() unsubscribes,
   lets the delivery finish, cancels the parked handler, joins it, and drains once more so a command published on
   the way out reaches its consumer — all before stop() returns, and in that order. */
TEST_CASE("brain: stop() cancels parked handlers, joins them, then delivers the commands they published on the way out",
          "[brain][lifecycle]") {
    aw::tobus::EventBusConfig cfg;
    auto bus = std::make_shared<aw::tobus::InProcessBus>(cfg);
    auto order = std::make_shared<btesting::OrderLog>();
    auto sub = bus->subscribe<aw::smlq_sfw::core::channel::SendTypingCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [order](aw::smlq_sfw::core::channel::SendTypingCommand) -> aw::tpl::threading::tasks::Task<void> {
            order->push("reply-delivered");
            co_return;
        });

    {
        aw::smlq_sfw::brain::Orchestrator brain(bus, std::make_shared<aw::smlq_sfw::core::ITelemetry>());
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

/* The lane parks on the bus's drain() before its first take, and drain() takes no token: this is the one shutdown
   shape the lane adds. A second subscriber holds a delivery in flight, so the lane's barrier cannot complete; stop()
   is called right then. Its own drain() waits for that delivery (bounded by the probe's sleep), then cancels and
   joins the lane, which resumes on a cancelled token and exits without handling the message. stop() must return
   promptly and nothing may be handled after it was called. */
TEST_CASE("brain: stop() returns while the lane is parked on the bus barrier", "[brain][lifecycle]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<btesting::OrderLog>();
    auto probe_done = std::make_shared<std::atomic<int>>(0);
    /* A slow sibling subscriber: its delivery is what keeps the dispatcher's in-flight count above zero. */
    auto probe = bus->subscribe<aw::smlq_sfw::core::channel::MessageReceivedEvent>(
        /* The capture is a shared_ptr copy and the subscription owns the callable for the whole co_await inside. */
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [probe_done](aw::smlq_sfw::core::channel::MessageReceivedEvent) -> aw::tpl::threading::tasks::Task<void> {
            co_await aw::tpl::threading::tasks::async_sleep(std::chrono::milliseconds{300});
            probe_done->fetch_add(1);
        });
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus, std::make_shared<aw::smlq_sfw::core::ITelemetry>());
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(
            std::make_unique<btesting::GatedHandler>(order, std::make_shared<btesting::GateState>()));
        brain.start();
        bus->publish(btesting::event_for("aaaaaaaaaaaaaaaa", 100, 1, "gated"));
        const auto t0 = std::chrono::steady_clock::now();
        brain.stop();
        const auto elapsed = std::chrono::steady_clock::now() - t0;
        /* Bounded by the probe's sleep plus slack — not the gate's, which is never opened. */
        REQUIRE(elapsed < std::chrono::seconds{2});
        REQUIRE(probe_done->load() == 1);
    }
    (void)probe; /* RAII: the sibling subscriber outlives the orchestrator and unsubscribes at scope end */
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items.empty());
}
