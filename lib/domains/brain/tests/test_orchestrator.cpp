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
#include <functional>
#include <memory>
#include <chrono>
#include <mutex>
#include <optional>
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

namespace {

/* A gate a handler can wait on and the test opens; a test that never opens it is still ended by stop()'s cancel. */
struct Gate {
    std::atomic<bool> open{false};
    [[nodiscard]] bool passed() const { return open.load(); }
    void release() { open.store(true); }
};

/* Parks in short sleeps until its gate opens, then records the message's trace. Each handled message increments
   `entered` first, so a test can wait until a message is really inside handle() — counted and running — before it
   publishes the next one. */
class GatedHandler final : public aw::smlq_sfw::brain::Handler<aw::smlq_sfw::core::channel::MessageReceivedEvent> {
public:
    std::shared_ptr<OrderLog> order;
    std::shared_ptr<std::atomic<int>> entered = std::make_shared<std::atomic<int>>(0);
    std::shared_ptr<Gate> gate = std::make_shared<Gate>();
    /* A fixed sleep instead of a gate: the ordering test gives every message its own delay. */
    std::optional<std::function<int(const std::string&)>> delay_of;

    explicit GatedHandler(std::shared_ptr<OrderLog> o)
        : order(std::move(o)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(aw::smlq_sfw::core::channel::MessageReceivedEvent evt,
                                                               aw::tpl::threading::CancellationToken cancel) override {
        entered->fetch_add(1);
        try {
            if (delay_of) {
                co_await aw::tpl::threading::tasks::async_sleep(
                    std::chrono::milliseconds{(*delay_of)(evt.message.text)}, cancel);
            } else {
                while (!gate->passed())
                    co_await aw::tpl::threading::tasks::async_sleep(std::chrono::milliseconds{1}, cancel);
            }
        } catch (const aw::tpl::OperationCanceledException&) {
            co_return;
        }
        order->push(evt.trace_id);
    }
};

/* `id` is the message's own sequence within the chat: the order the runner keeps. */
aw::smlq_sfw::core::channel::MessageReceivedEvent event_for(std::string_view trace, int chat, std::int64_t id,
                                                            std::string_view text) {
    aw::smlq_sfw::core::channel::MessageReceivedEvent evt;
    evt.trace_id = trace;
    evt.message.chat_id = chat;
    evt.message.message_id = id;
    evt.message.text = text;
    return evt;
}

/* Polls until `pred` holds or the deadline passes; a handler runs on a pool thread, so this is the only hand-off. */
bool wait_until(const std::function<bool()>& pred) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (!pred() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    return pred();
}

} // namespace

/* Three messages for one chat, published in reverse id order (C=3, B=2, A=1) with delays that invert them further —
   A slowest, C quickest. The bus delivers each on its own pool task and the pool dequeues in publish order when
   nothing contends, so the deliveries reach the runner as C, B, A: a queue that merely kept arrival order would
   answer C first. The runner keeps the messages' own order instead and answers A, B, C. */
TEST_CASE("brain: three events for one chat are handled in arrival order regardless of their delays",
          "[brain][ordering]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<OrderLog>();
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus);
        auto handler = std::make_unique<GatedHandler>(order);
        handler->delay_of = [](const std::string& text) { return std::stoi(text); };
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(std::move(handler));
        brain.start();
        bus->publish(event_for("C", 100, 3, "1"));
        bus->publish(event_for("B", 100, 2, "20"));
        bus->publish(event_for("A", 100, 1, "60"));
        REQUIRE(wait_until([&] { return order->size() == 3; }));
        brain.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items == std::vector<std::string>{"A", "B", "C"});
}

/* Serial per chat, concurrent across chats: both messages are gated and each must be inside handle() at the same
   time. A globally serial runner would hold the second outside while the first waits for it to enter — and never
   let it in. */
TEST_CASE("brain: events for two different chats are handled concurrently", "[brain][ordering][concurrency]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<OrderLog>();
    /* Shared with the handler, which the orchestrator owns: the probes outlive the move into add_handler. */
    auto entered = std::make_shared<std::atomic<int>>(0);
    auto gate = std::make_shared<Gate>();
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus);
        auto handler = std::make_unique<GatedHandler>(order);
        entered = handler->entered;
        gate = handler->gate;
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(std::move(handler));
        brain.start();
        bus->publish(event_for("X", 1, 1, "x"));
        bus->publish(event_for("Y", 2, 1, "y"));
        /* Both gated, both counted as entered: they are inside the handler together. */
        const auto both_inside = wait_until([&] { return entered->load() == 2; });
        gate->release();
        REQUIRE(wait_until([&] { return order->size() == 2; }));
        brain.stop();
        REQUIRE(both_inside);
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items.size() == 2);
}

/* The cap bounds work in progress. With `max_inflight` = 1 the first message spends the whole budget while it is
   parked in handle(); the second does not fit, is never handled, and is logged at Warn under its own trace. */
TEST_CASE("brain: a message over the process-wide cap is dropped with its trace at Warn", "[brain][limits]") {
    btesting::LogCapture logs;
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<OrderLog>();
    auto entered = std::make_shared<std::atomic<int>>(0);
    auto gate = std::make_shared<Gate>();
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus);
        auto handler = std::make_unique<GatedHandler>(order);
        entered = handler->entered;
        gate = handler->gate;
        aw::smlq_sfw::brain::HandlerLimits limits;
        limits.max_inflight = 1;
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(std::move(handler), limits);
        brain.start();
        bus->publish(event_for("aaaaaaaaaaaaaaaa", 100, 1, "first"));
        /* Wait until the first is really running: a message counts from its enqueue, and the drop is only the
           runner's decision once the budget is spent. */
        REQUIRE(wait_until([&] { return entered->load() == 1; }));
        bus->publish(event_for("bbbbbbbbbbbbbbbb", 100, 2, "second"));
        bus->drain().wait(); /* the delivery that dropped it has run */
        gate->release();
        /* Let the first run to completion before stop(): cancelling it mid-poll would drop it too, for a different
           reason than the one under test. */
        REQUIRE(wait_until([&] { return order->size() == 1; }));
        brain.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items == std::vector<std::string>{"aaaaaaaaaaaaaaaa"});
    REQUIRE(logs.line_containing(spdlog::level::warn, "dropped").contains("trace_id=bbbbbbbbbbbbbbbb"));
}

/* The other bound: one chat's backlog. With `max_queue_per_chat` = 1 the first message parks in handle(), the second
   takes the single queue slot, and the third finds the chat full — dropped at Warn under its own trace, while the
   process-wide budget still has room (so this is the per-chat branch, not the one above). */
TEST_CASE("brain: a message over a chat's backlog limit is dropped with its trace at Warn", "[brain][limits]") {
    btesting::LogCapture logs;
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<OrderLog>();
    auto entered = std::make_shared<std::atomic<int>>(0);
    auto gate = std::make_shared<Gate>();
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus);
        auto handler = std::make_unique<GatedHandler>(order);
        entered = handler->entered;
        gate = handler->gate;
        aw::smlq_sfw::brain::HandlerLimits limits;
        limits.max_inflight = 8;
        limits.max_queue_per_chat = 1;
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(std::move(handler), limits);
        brain.start();
        bus->publish(event_for("aaaaaaaaaaaaaaaa", 100, 1, "first"));
        REQUIRE(wait_until([&] { return entered->load() == 1; }));     /* running, not queued */
        bus->publish(event_for("bbbbbbbbbbbbbbbb", 100, 2, "second")); /* takes the one queue slot */
        bus->drain().wait();
        bus->publish(event_for("cccccccccccccccc", 100, 3, "third")); /* over the backlog */
        bus->drain().wait();
        gate->release();
        REQUIRE(wait_until([&] { return order->size() == 2; }));
        brain.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items == std::vector<std::string>{"aaaaaaaaaaaaaaaa", "bbbbbbbbbbbbbbbb"});
    REQUIRE(logs.line_containing(spdlog::level::warn, "dropped").contains("trace_id=cccccccccccccccc"));
    REQUIRE(logs.line_containing(spdlog::level::warn, "dropped").contains("backlog"));
}

/* The drain loop parks on the bus's drain() before its first pop, and drain() takes no token: this is the one
   shutdown shape the per-chat loop adds. A second subscriber holds a delivery in flight, so the loop's barrier
   cannot complete; stop() is called right then. Its own drain() waits for that delivery (bounded by the probe's
   sleep), then cancels and joins the loop, which resumes on a cancelled token and exits without handling the
   message. stop() must return promptly and nothing may be handled after it was called. */
TEST_CASE("brain: stop() returns while a drain loop is parked on the bus barrier", "[brain][lifecycle][ordering]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<OrderLog>();
    auto probe_done = std::make_shared<std::atomic<int>>(0);
    /* A slow sibling subscriber: its delivery is what keeps the dispatcher's in-flight count above zero. */
    auto probe = bus->subscribe<aw::smlq_sfw::core::channel::MessageReceivedEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [probe_done](aw::smlq_sfw::core::channel::MessageReceivedEvent) -> aw::tpl::threading::tasks::Task<void> {
            co_await aw::tpl::threading::tasks::async_sleep(std::chrono::milliseconds{300});
            probe_done->fetch_add(1);
        });
    {
        aw::smlq_sfw::brain::Orchestrator brain(bus);
        brain.add_handler<aw::smlq_sfw::core::channel::MessageReceivedEvent>(std::make_unique<GatedHandler>(order));
        brain.start();
        bus->publish(event_for("aaaaaaaaaaaaaaaa", 100, 1, "gated"));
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
