/** @file test_turn.cpp The turn request itself: the channel's message and the engine's intent as one event, the batch
    key that keeps the two apart, the sequence order inside a batch, and the one lane across every trigger */

#include "brain/orchestrator.hpp"
#include "core/events/channel.hpp"
#include "core/events/proactive.hpp"
#include "core/events/turn.hpp"

#include "testing.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/operation_canceled_exception.hpp>
#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace brain = aw::smlq_sfw::brain;
namespace core = aw::smlq_sfw::core;
namespace events = aw::smlq_sfw::core::events;
namespace tasks = aw::tpl::threading::tasks;
namespace btesting = aw::smlq_sfw::brain::testing;

namespace {

using btesting::event_for;

/* The turns the lane handed over, in the order it did: one entry per batch, and the trace of every request in it.
   Written from a pool thread, read by the test under the mutex. */
struct Batches {
    std::mutex mu;
    std::vector<std::size_t> sizes;
    std::vector<events::TurnTrigger> triggers;
    std::vector<std::string> traces;
};

/* A park-then-record handler over the turn request, the same shape as the runner's own fixture: `peak` is the most
   handle_batch() bodies running at once, which is the one thing RULE-BRAIN-01 forbids from being two. */
class GatedTurnHandler final : public brain::Handler<events::TurnRequestEvent> {
public:
    GatedTurnHandler(std::shared_ptr<btesting::GateState> state, std::shared_ptr<Batches> batches)
        : state_(std::move(state)),
          batches_(std::move(batches)) {}

    [[nodiscard]] tasks::Task<void> handle(events::TurnRequestEvent request,
                                           aw::tpl::threading::CancellationToken cancel) override {
        std::deque<events::TurnRequestEvent> one;
        one.push_back(std::move(request));
        co_await handle_batch(std::move(one), cancel);
    }

    [[nodiscard]] tasks::Task<void> handle_batch(std::deque<events::TurnRequestEvent> batch,
                                                 aw::tpl::threading::CancellationToken cancel) override {
        state_->entered.fetch_add(1);
        enter();
        try {
            while (!state_->gate->passed())
                co_await tasks::async_sleep(std::chrono::milliseconds{1}, cancel);
        } catch (const aw::tpl::OperationCanceledException&) {
            leave();
            co_return;
        }
        {
            std::scoped_lock lock(batches_->mu);
            batches_->sizes.push_back(batch.size());
            batches_->triggers.push_back(batch.front().trigger);
            for (const auto& request : batch)
                batches_->traces.push_back(request.trace_id);
        }
        leave();
    }

private:
    void enter() {
        const int now = inside_.fetch_add(1) + 1;
        for (int seen = state_->peak.load(); now > seen; seen = state_->peak.load()) {
            if (state_->peak.compare_exchange_weak(seen, now)) break;
        }
    }
    void leave() { inside_.fetch_sub(1); }

    std::shared_ptr<btesting::GateState> state_;
    std::shared_ptr<Batches> batches_;
    std::atomic<int> inside_{0};
};

/* One accepted message, translated: the same call the app's intake makes. */
events::TurnRequestEvent inbound_turn(std::string_view trace, core::ChatId chat, core::MessageId id,
                                      std::string_view text) {
    return events::request_for(event_for(trace, chat, id, text));
}

/* One approved intent, translated the same way: the chat, the engine's own sequence and the trace it was published
   with. */
events::TurnRequestEvent proactive_turn(std::string_view trace, core::ChatId chat, core::MessageId sequence) {
    return events::request_for(events::ProactiveIntentEvent{std::string{trace}, chat, sequence,
                                                            events::ProactiveTrigger::timer, core::Timestamp{}});
}

/* The production batch key: one conversation, one trigger. `create_orchestrator` passes exactly this. */
brain::BatchKey batch_key(const events::TurnRequestEvent& turn) {
    return brain::BatchKey{turn.chat_id, static_cast<std::uint8_t>(turn.trigger)};
}

} // namespace

/* What the bus carries before and after the intake: the channel's fact and the engine's decision are the same request
   to Brain — the trace and the id preserved, the message the burst, or nothing to answer at all. */
TEST_CASE("brain: a channel message and an engine intent become the one turn request", "[brain][turn]") {
    SECTION("an accepted message is the burst the reply answers") {
        const auto message = event_for("0123456789abcdef", 7, 5, "hello", 9);
        const auto request = events::request_for(message);
        REQUIRE(request.trace_id == message.trace_id);
        REQUIRE(request.chat_id == 7);
        REQUIRE(request.sequence == 5);
        REQUIRE(request.trigger == events::TurnTrigger::inbound);
        REQUIRE(request.messages.size() == 1);
        REQUIRE(request.messages.front().message_id == 5);
        REQUIRE(request.messages.front().sender_user_id == 9);
        REQUIRE(request.messages.front().text == "hello");
    }
    SECTION("an intent is a turn with nothing to answer") {
        const events::ProactiveIntentEvent intent{"fedcba9876543210", 42, 3, events::ProactiveTrigger::timer,
                                                  core::Timestamp{}};
        const auto request = events::request_for(intent);
        REQUIRE(request.trace_id == intent.trace_id);
        REQUIRE(request.chat_id == 42);
        REQUIRE(request.sequence == 3);
        REQUIRE(request.trigger == events::TurnTrigger::proactive);
        REQUIRE(request.messages.empty());
    }
}

/* The batch key: the two triggers of one chat are never one reply, so a proactive turn cannot be answered as part of
   an inbound burst — and the one lane still serialises them, which is RULE-BRAIN-01's other half. */
TEST_CASE("brain: an inbound turn and a proactive turn of one chat are two batches on the one lane",
          "[brain][lane][RULE-BRAIN-01]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto state = std::make_shared<btesting::GateState>();
    auto batches = std::make_shared<Batches>();
    {
        brain::Orchestrator orchestrator(bus, telemetry);
        orchestrator.add_handler<events::TurnRequestEvent>(std::make_unique<GatedTurnHandler>(state, batches),
                                                           /* limits */ {}, /* priority */ {}, batch_key);
        orchestrator.start();
        bus->publish(inbound_turn("aaaaaaaaaaaaaaaa", 100, 1, "hello"));
        REQUIRE(btesting::wait_until([&] { return state->entered.load() == 1; }));
        bus->publish(proactive_turn("bbbbbbbbbbbbbbbb", 100, 2));
        bus->drain().wait();
        state->gate->release();
        REQUIRE(btesting::wait_until([&] { return state->entered.load() == 2; }));
        orchestrator.stop();
    }
    /* One lane: the proactive turn waited for the inbound one and never ran beside it. */
    REQUIRE(state->peak.load() == 1);
    std::scoped_lock lock(batches->mu);
    /* Two batches of one request each, not one batch of two: the key is what keeps the two turns apart. */
    REQUIRE(batches->sizes == std::vector<std::size_t>{1, 1});
    REQUIRE(batches->triggers ==
            std::vector<events::TurnTrigger>{events::TurnTrigger::inbound, events::TurnTrigger::proactive});
    REQUIRE(batches->traces == std::vector<std::string>{"aaaaaaaaaaaaaaaa", "bbbbbbbbbbbbbbbb"});
}

/* Three turn requests for one chat, published in reverse id order while the lane is busy: the batch is handed over by
   `sequence`, not by arrival — the same order the reply path relies on, through the translated request. */
TEST_CASE("brain: three turns for one chat are taken in sequence order, not arrival order",
          "[brain][lane][ordering][RULE-BRAIN-02]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto state = std::make_shared<btesting::GateState>();
    auto batches = std::make_shared<Batches>();
    {
        brain::Orchestrator orchestrator(bus, telemetry);
        orchestrator.add_handler<events::TurnRequestEvent>(std::make_unique<GatedTurnHandler>(state, batches),
                                                           /* limits */ {}, /* priority */ {}, batch_key);
        orchestrator.start();
        bus->publish(inbound_turn("aaaaaaaaaaaaaaaa", 100, 1, "first"));
        REQUIRE(btesting::wait_until([&] { return state->entered.load() == 1; }));
        bus->publish(inbound_turn("cccccccccccccccc", 100, 3, "third"));
        bus->drain().wait();
        bus->publish(inbound_turn("bbbbbbbbbbbbbbbb", 100, 2, "second"));
        bus->drain().wait();
        state->gate->release();
        REQUIRE(btesting::wait_until([&] { return state->entered.load() == 2; }));
        orchestrator.stop();
    }
    std::scoped_lock lock(batches->mu);
    /* The parked one alone, then the batch the other two joined in id order. */
    REQUIRE(batches->sizes == std::vector<std::size_t>{1, 2});
    REQUIRE(batches->traces == std::vector<std::string>{"aaaaaaaaaaaaaaaa", "bbbbbbbbbbbbbbbb", "cccccccccccccccc"});
}
