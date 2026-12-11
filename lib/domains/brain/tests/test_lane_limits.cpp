/** @file test_lane_limits.cpp the lane's two bounds: the waiting chats, the process-wide budget, and what a drop
    reports */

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

/* The waiting bound counts chats. One slot is free, a contact takes it, and the next contact arrives with the lane
   still busy in the first reply: it is dropped whole, with one Warn under its own trace and one counter increment,
   and — because a dropped message never reaches a handler — nothing is ever sent to its chat: no fallback, no "busy"
   text. */
TEST_CASE("brain: a contact arriving at a full waiting lane is dropped whole with its trace at Warn",
          "[brain][limits][lane][RULE-BRAIN-04][E2E-BRAIN-04]") {
    btesting::LogCapture logs;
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
        bus->publish(event_for("aaaaaaaaaaaaaaaa", 100, 1, "first"));
        REQUIRE(wait_until([&] { return state->entered.load() == 1; }));
        bus->publish(event_for("bbbbbbbbbbbbbbbb", 5, 1, "second")); /* the one waiting slot */
        bus->drain().wait();
        bus->publish(event_for("cccccccccccccccc", 6, 1, "third")); /* over the lane */
        bus->drain().wait();
        state->gate->release();
        REQUIRE(wait_until([&] { return order->size() == 2; }));
        orchestrator.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items == std::vector<std::string>{"aaaaaaaaaaaaaaaa", "bbbbbbbbbbbbbbbb"});
    REQUIRE(logs.line_containing(spdlog::level::warn, "dropped")
                .contains("brain: message dropped trace_id=cccccccccccccccc chat_id=6 — waiting queue full"));
    REQUIRE(telemetry->lane_full_drops.load() == 1);
    REQUIRE(telemetry->inflight_drops.load() == 0);
    /* The lane emptied: the gauge follows the waiting chats, not the messages. */
    REQUIRE(telemetry->waiting_chats.load() == 0);
}

/* The bound counts contacts only: it exists so the husband is never the one dropped for a contact's slot. His chat
   arrives over the full lane, is admitted, and leaves before the contact that was already waiting — the two rules
   in one scenario. */
TEST_CASE("brain: the husband is admitted over a full waiting lane and answered first",
          "[brain][limits][lane][RULE-BRAIN-03][RULE-BRAIN-04][E2E-BRAIN-03]") {
    btesting::LogCapture logs;
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<btesting::OrderLog>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto state = std::make_shared<btesting::GateState>();
    auto handler = std::make_unique<btesting::GatedHandler>(order, state);
    {
        Orchestrator orchestrator(bus, telemetry);
        orchestrator.add_handler<ch::MessageReceivedEvent>(
            std::move(handler), HandlerLimits{.max_inflight = 32, .max_waiting_chats = 1}, btesting::is_husband);
        orchestrator.start();
        bus->publish(event_for("busy", 100, 1, "working"));
        REQUIRE(wait_until([&] { return state->entered.load() == 1; }));
        bus->publish(event_for("contact", 5, 1, "hi")); /* fills the one waiting slot */
        bus->drain().wait();
        bus->publish(event_for("husband", 9, 1, "hello", btesting::kHusbandUserId));
        bus->drain().wait();
        state->gate->release();
        REQUIRE(wait_until([&] { return order->size() == 3; }));
        orchestrator.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items == std::vector<std::string>{"busy", "husband", "contact"});
    REQUIRE(logs.line_containing(spdlog::level::warn, "dropped").empty());
    REQUIRE(telemetry->lane_full_drops.load() == 0);
}

/* The other bound, on the husband's own chat too: `max_inflight` counts every message the runner holds, so with a
   budget of one his first message spends it while parked in handle() and his second is dropped — the lane's cap is
   not the husband's exemption. The drop is the same Warn with the budget's wording. */
TEST_CASE("brain: a message over the process-wide cap is dropped with its trace at Warn",
          "[brain][limits][lane][RULE-BRAIN-04][E2E-BRAIN-05]") {
    btesting::LogCapture logs;
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto order = std::make_shared<btesting::OrderLog>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto state = std::make_shared<btesting::GateState>();
    auto handler = std::make_unique<btesting::GatedHandler>(order, state);
    {
        Orchestrator orchestrator(bus, telemetry);
        orchestrator.add_handler<ch::MessageReceivedEvent>(
            std::move(handler), HandlerLimits{.max_inflight = 1, .max_waiting_chats = 32}, btesting::is_husband);
        orchestrator.start();
        bus->publish(event_for("aaaaaaaaaaaaaaaa", 9, 1, "first", btesting::kHusbandUserId));
        /* Wait until the first is really running: a message counts from its enqueue, and the drop is only the
           runner's decision once the budget is spent. */
        REQUIRE(wait_until([&] { return state->entered.load() == 1; }));
        bus->publish(event_for("bbbbbbbbbbbbbbbb", 9, 2, "second", btesting::kHusbandUserId));
        bus->drain().wait(); /* the delivery that dropped it has run */
        state->gate->release();
        /* Let the first run to completion before stop(): cancelling it mid-poll would drop it too, for a different
           reason than the one under test. */
        REQUIRE(wait_until([&] { return order->size() == 1; }));
        orchestrator.stop();
    }
    std::scoped_lock lock(order->mu);
    REQUIRE(order->items == std::vector<std::string>{"aaaaaaaaaaaaaaaa"});
    REQUIRE(logs.line_containing(spdlog::level::warn, "dropped")
                .contains("brain: message dropped trace_id=bbbbbbbbbbbbbbbb chat_id=9 — process-wide limit"));
    REQUIRE(telemetry->inflight_drops.load() == 1);
    REQUIRE(telemetry->lane_full_drops.load() == 0);
}
