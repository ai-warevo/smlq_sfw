/** @file test_lane_order.cpp who is answered next: one lane per handler, one batch per chat, the husband's tier */

#include "brain/orchestrator.hpp"
#include "core/events/channel.hpp"

#include "testing.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace ch = aw::smlq_sfw::core::channel;
using aw::smlq_sfw::brain::HandlerLimits;
using aw::smlq_sfw::brain::Orchestrator;
namespace btesting = aw::smlq_sfw::brain::testing;
using btesting::event_for;
using btesting::wait_until;

/* Two chats, both parked in the handler until the test opens the gate: only the lane's rule keeps the second out.
   The peak — the most handle() bodies running at once — is what pins it: a per-chat runner lets both in and reads
   2, and the reply order then follows whichever delay ends first. */
TEST_CASE("brain: a second chat waits until the first reply is done", "[brain][lane][RULE-BRAIN-01]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<btesting::OrderLog>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto state = std::make_shared<btesting::GateState>();
    auto handler = std::make_unique<btesting::GatedHandler>(order, state);
    {
        Orchestrator orchestrator(bus, telemetry);
        orchestrator.add_handler<ch::MessageReceivedEvent>(std::move(handler));
        orchestrator.start();
        bus->publish(event_for("X", 1, 1, "x"));
        REQUIRE(wait_until([&] { return state->entered.load() == 1; })); /* X is inside handle(), the lane is busy */
        bus->publish(event_for("Y", 2, 1, "y"));
        bus->drain().wait(); /* Y is queued while X is parked */
        state->gate->release();
        REQUIRE(wait_until([&] { return order->size() == 2; }));
        orchestrator.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(state->peak.load() == 1);
    REQUIRE(order->items == std::vector<std::string>{"X", "Y"});
}

/* The husband's message arrives while a contact's reply is parked in the handler: it waits its turn, so the reply
   that is already running completes first and the husband's is answered right after. A lane that preempted would
   cancel the parked handler — which then never pushes — and the order would have one item. */
TEST_CASE("brain: the husband's message does not preempt a reply that is already running",
          "[brain][lane][RULE-BRAIN-01][E2E-BRAIN-01]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<btesting::OrderLog>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto state = std::make_shared<btesting::GateState>();
    auto handler = std::make_unique<btesting::GatedHandler>(order, state);
    {
        Orchestrator orchestrator(bus, telemetry);
        orchestrator.add_handler<ch::MessageReceivedEvent>(std::move(handler), {}, btesting::is_husband);
        orchestrator.start();
        bus->publish(event_for("contact", 5, 1, "hi"));
        REQUIRE(wait_until([&] { return state->entered.load() == 1; }));
        bus->publish(event_for("husband", 9, 1, "you there?", btesting::kHusbandUserId));
        bus->drain().wait();
        state->gate->release();
        REQUIRE(wait_until([&] { return order->size() == 2; }));
        orchestrator.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(state->peak.load() == 1);
    REQUIRE(order->items == std::vector<std::string>{"contact", "husband"});
}

/* Three messages for one chat, and a batch must yield them by message id, not by arrival. A (id 1) is published
   first and parked in the gated handler, so the lane is busy inside handle() and no barrier is involved; C (id 3)
   and then B (id 2) are published while it is parked, each followed by bus->drain().wait(), so both are queued
   before the lane looks again, and C arrived before B. The sorted batch hands B, then C: a batch that merely kept
   arrival order would answer C first.

   The bound of one waiting chat is the coalescing pin: C opens chat 100's waiting entry and B must join it — an
   implementation that queued a second message as a second entry would be refused there and never answer B. The
   gauge reads 1 while both wait, because one chat is waiting.

   This is also where the lane's one precondition shows: the first take waits for drain() so that the burst
   published so far is queued, which orders a chat correctly only when its messages are published in message_id
   order — what the channel does, since TDLib delivers a chat's messages in order. An earlier version published in
   reverse id order and relied on the three publishes outrunning the first delivery callback; on a loaded CI runner
   main was preempted after the second publish, the barrier saw only {C, B} and took B. That was the test violating
   the contract, not the runner. */
TEST_CASE("brain: three events for one chat are taken in message_id order, not arrival order",
          "[brain][lane][ordering][RULE-BRAIN-02][E2E-BRAIN-02]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<btesting::OrderLog>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto state = std::make_shared<btesting::GateState>();
    auto handler = std::make_unique<btesting::GatedHandler>(order, state);
    {
        Orchestrator orchestrator(bus, telemetry);
        orchestrator.add_handler<ch::MessageReceivedEvent>(std::move(handler),
                                                           HandlerLimits{.max_inflight = 32, .max_waiting_chats = 1});
        orchestrator.start();
        bus->publish(event_for("A", 100, 1, "first"));
        REQUIRE(wait_until([&] { return state->entered.load() == 1; })); /* A is inside handle(): the lane is busy */
        bus->publish(event_for("C", 100, 3, "third"));
        bus->drain().wait(); /* C is in the waiting batch */
        bus->publish(event_for("B", 100, 2, "second"));
        bus->drain().wait(); /* B joined C's batch, in id order */
        REQUIRE(telemetry->waiting_chats.load() == 1);
        state->gate->release();
        REQUIRE(wait_until([&] { return order->size() == 3; }));
        orchestrator.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items == std::vector<std::string>{"A", "B", "C"});
}

/* Two contacts and the husband wait while a third conversation is answered. The contacts reach the queue chat 7
   before chat 3 — a drain between the two publishes makes that order the deliveries' own, since across chats the bus
   promises none — and must still be answered 7 then 3: the tiers are FIFO by arrival, not by chat id. The husband
   arrives last and leaves first: priority reorders the waiting queue and nothing else. */
TEST_CASE("brain: waiting chats are answered in arrival order, the husband's first",
          "[brain][lane][ordering][RULE-BRAIN-03]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<btesting::OrderLog>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto state = std::make_shared<btesting::GateState>();
    auto handler = std::make_unique<btesting::GatedHandler>(order, state);
    {
        Orchestrator orchestrator(bus, telemetry);
        orchestrator.add_handler<ch::MessageReceivedEvent>(std::move(handler), {}, btesting::is_husband);
        orchestrator.start();
        bus->publish(event_for("busy", 100, 1, "working"));
        REQUIRE(wait_until([&] { return state->entered.load() == 1; }));
        bus->publish(event_for("seven", 7, 1, "seven"));
        bus->drain().wait();
        bus->publish(event_for("three", 3, 1, "three"));
        bus->drain().wait();
        bus->publish(event_for("husband", 9, 1, "hello", btesting::kHusbandUserId));
        bus->drain().wait();
        state->gate->release();
        REQUIRE(wait_until([&] { return order->size() == 4; }));
        orchestrator.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items == std::vector<std::string>{"busy", "husband", "seven", "three"});
}
