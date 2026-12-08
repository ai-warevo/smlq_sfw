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
#include <stdexcept>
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

/* Registers a callback that throws, then parks. `CancellationToken::register_callback` is a public seam, so a
   throwing callback is a collaborator's cleanup failing inside stop()'s cancel() — the one failure the runner
   cannot assume away. The registration comes first, so a test that sees "parked" knows the thrower is armed. */
class ThrowingCallbackHandler final
    : public aw::smlq_sfw::brain::Handler<aw::smlq_sfw::core::channel::MessageReceivedEvent> {
public:
    explicit ThrowingCallbackHandler(std::shared_ptr<btesting::OrderLog> order)
        : order_(std::move(order)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(aw::smlq_sfw::core::channel::MessageReceivedEvent,
                                                               aw::tpl::threading::CancellationToken cancel) override {
        cancel.register_callback([] { throw std::runtime_error("a cancellation callback failed"); });
        order_->push("parked");
        try {
            co_await aw::tpl::threading::tasks::async_sleep(std::chrono::seconds{600}, cancel);
        } catch (const aw::tpl::OperationCanceledException&) {
            order_->push("cancelled");
            co_return;
        }
        order_->push("completed");
    }

private:
    std::shared_ptr<btesting::OrderLog> order_;
};

/* Parks in a sleep it does not catch: cancellation comes out of handle() as the runner's own signal, which is the
   path that releases the queue. A handler that catches it returns normally, the lane carries on and the runner's
   release() never runs. */
class UncaughtParkHandler final
    : public aw::smlq_sfw::brain::Handler<aw::smlq_sfw::core::channel::MessageReceivedEvent> {
public:
    explicit UncaughtParkHandler(std::shared_ptr<btesting::OrderLog> order)
        : order_(std::move(order)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(aw::smlq_sfw::core::channel::MessageReceivedEvent evt,
                                                               aw::tpl::threading::CancellationToken cancel) override {
        order_->push(evt.trace_id);
        co_await aw::tpl::threading::tasks::async_sleep(std::chrono::seconds{600}, cancel);
        order_->push("completed");
    }

private:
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

/* A cancellation callback is a collaborator's code and it can throw; the token runs every callback and rethrows
   the first. The join still happens — the cancelled handler finished before stop() returned — and the failure is
   one Error line, not an exception escaping a path whose endpoint is an implicitly noexcept destructor. */
TEST_CASE("brain: a cancellation callback that throws does not stop the shutdown from joining the lane",
          "[brain][lifecycle]") {
    btesting::LogCapture logs;
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<btesting::OrderLog>();
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus, std::make_shared<aw::smlq_sfw::core::ITelemetry>());
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(
            std::make_unique<ThrowingCallbackHandler>(order));
        brain.start();
        bus->publish(btesting::event_for("aaaaaaaaaaaaaaaa", 100, 1, "ping"));
        REQUIRE(btesting::wait_until([&] { return order->size() == 1; }));
        brain.stop();
        /* The cancelled handler ran to completion before stop() returned: the throw skipped neither the join nor
           the rest of the shutdown sequence. */
        std::scoped_lock lock(order->mu);
        REQUIRE(order->items == std::vector<std::string>{"parked", "cancelled"});
    }
    REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "cancellation callback threw").empty());
}

/* What a cancelled lane still held is given back: the message in hand and the waiting batch leave the inflight
   count, the waiting gauge drops to zero, and a fresh orchestrator on the same bus finds its own cap whole. */
TEST_CASE("brain: a stopped runner leaves no counters behind", "[brain][lifecycle][limits]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto order = std::make_shared<btesting::OrderLog>();
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus, telemetry);
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(
            std::make_unique<UncaughtParkHandler>(order),
            aw::smlq_sfw::brain::HandlerLimits{.max_inflight = 2, .max_waiting_chats = 2});
        brain.start();
        bus->publish(btesting::event_for("aaaaaaaaaaaaaaaa", 100, 1, "parked"));
        REQUIRE(btesting::wait_until([&] { return order->size() == 1; }));
        bus->publish(btesting::event_for("bbbbbbbbbbbbbbbb", 200, 1, "waiting"));
        bus->drain().wait();
        REQUIRE(telemetry->waiting_chats.load() == 1);
        brain.stop(); /* cancels the parked message and releases the waiting batch */
    }
    /* The gauge reports the queue that exists, not the one that did: nothing waits after the stop. */
    REQUIRE(telemetry->waiting_chats.load() == 0);

    /* A stop that left its count behind would spend the next runner's budget: this one is a new runner with a
       one-message cap, and it admits exactly one message before dropping the second. */
    auto fresh_state = std::make_shared<btesting::GateState>();
    auto fresh_order = std::make_shared<btesting::OrderLog>();
    auto fresh_telemetry = std::make_shared<btesting::RecordingTelemetry>();
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus, fresh_telemetry);
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(
            std::make_unique<btesting::GatedHandler>(fresh_order, fresh_state),
            aw::smlq_sfw::brain::HandlerLimits{.max_inflight = 1, .max_waiting_chats = 2});
        brain.start();
        bus->publish(btesting::event_for("cccccccccccccccc", 300, 1, "first"));
        REQUIRE(btesting::wait_until([&] { return fresh_state->entered.load() == 1; }));
        bus->publish(btesting::event_for("dddddddddddddddd", 300, 2, "second"));
        bus->drain().wait();
        REQUIRE(fresh_telemetry->inflight_drops.load() == 1);
        fresh_state->gate->release();
        REQUIRE(btesting::wait_until([&] { return fresh_order->size() == 1; }));
        brain.stop();
    }
}

/* A stop is terminal at both levels: the orchestrator refuses start() with one Error, and the runner's own guard
   refuses the subscription — so nothing stays subscribed that would accept deliveries only to drop them. */
TEST_CASE("brain: start() after stop() is refused, by the orchestrator and by the runner", "[brain][lifecycle]") {
    btesting::LogCapture logs;
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<btesting::OrderLog>();
    auto state = std::make_shared<btesting::GateState>();
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus, std::make_shared<aw::smlq_sfw::core::ITelemetry>());
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(
            std::make_unique<btesting::GatedHandler>(order, state));
        brain.start();
        brain.stop();
        brain.start();
        REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "a stopped orchestrator is terminal").empty());
        bus->publish(btesting::event_for("aaaaaaaaaaaaaaaa", 100, 1, "ignored"));
        bus->drain().wait();
        REQUIRE(state->entered.load() == 0);
    }

    /* The runner's guard, driven directly: an owner that starts it again after its stop() gets an Error and no
       second subscription. */
    aw::tpl::threading::CancellationTokenSource cancel;
    aw::tpl::threading::tasks::TaskGroup tasks;
    {
        aw::smlq_sfw::brain::HandlerRunner<aw::smlq_sfw::core::channel::MessageReceivedEvent> runner(
            bus, std::make_unique<btesting::GatedHandler>(order, state), cancel, tasks,
            std::make_shared<aw::smlq_sfw::core::ITelemetry>());
        runner.start();
        runner.stop();
        runner.start();
        REQUIRE_FALSE(logs.line_containing(spdlog::level::err, "a runner's stop() is terminal").empty());
        bus->publish(btesting::event_for("bbbbbbbbbbbbbbbb", 200, 1, "ignored"));
        bus->drain().wait();
        REQUIRE(state->entered.load() == 0);
        REQUIRE(order->size() == 0);
    }
}
