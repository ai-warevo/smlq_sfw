/** @file test_turn_intake.cpp The app's intake: the channel's message and the engine's intent each become one turn
    request on the bus, the field the producer had is the field the turn carries, and a stop ends the translation */

#include "core/events/channel.hpp"
#include "core/events/proactive.hpp"
#include "core/events/turn.hpp"
#include "wiring/turn_intake.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace core = aw::smlq_sfw::core;
namespace app = aw::smlq_sfw::app::wiring;
namespace ch = aw::smlq_sfw::core::channel;
namespace events = aw::smlq_sfw::core::events;
namespace tasks = aw::tpl::threading::tasks;

namespace {

/* Everything the intake published, in delivery order. */
struct Capture {
    std::mutex mu;
    std::vector<events::TurnRequestEvent> requests;
};

} // namespace

/* Both producers, one request shape: a message arrives as the burst the reply answers and an intent as a turn with
   nothing to answer, each with the trace and the id its producer gave it. `stop()` then ends the translation: the
   publishers keep working, and no second request is published. */
TEST_CASE("app: the intake publishes one turn request per producer event, and stops translating on stop()",
          "[app][turn]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto capture = std::make_shared<Capture>();
    auto subscription = bus->subscribe<events::TurnRequestEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [capture](events::TurnRequestEvent request) -> tasks::Task<void> {
            std::scoped_lock lock(capture->mu);
            capture->requests.push_back(std::move(request));
            co_return;
        });

    app::TurnIntake intake{bus};
    ch::MessageReceivedEvent message;
    message.trace_id = "0123456789abcdef";
    message.message.chat_id = 42;
    message.message.message_id = 7;
    message.message.sender_user_id = 9;
    message.message.text = "hello";
    bus->publish(message);
    bus->publish(
        events::ProactiveIntentEvent{"fedcba9876543210", 42, 3, events::ProactiveTrigger::timer, core::Timestamp{}});
    bus->drain().wait();

    {
        std::scoped_lock lock(capture->mu);
        /* The bus promises no order between two deliveries, so the two requests are found by what they are, not by
           where they landed; the turn handler's lane is what sorts them. */
        REQUIRE(capture->requests.size() == 2);
        const auto inbound =
            std::ranges::find(capture->requests, events::TurnTrigger::inbound, &events::TurnRequestEvent::trigger);
        REQUIRE(inbound != capture->requests.end());
        REQUIRE(inbound->trace_id == message.trace_id);
        REQUIRE(inbound->chat_id == 42);
        REQUIRE(inbound->sequence == 7);
        REQUIRE(inbound->messages.size() == 1);
        REQUIRE(inbound->messages.front().text == "hello");
        const auto proactive =
            std::ranges::find(capture->requests, events::TurnTrigger::proactive, &events::TurnRequestEvent::trigger);
        REQUIRE(proactive != capture->requests.end());
        REQUIRE(proactive->trace_id == "fedcba9876543210");
        REQUIRE(proactive->chat_id == 42);
        REQUIRE(proactive->sequence == 3);
        REQUIRE(proactive->messages.empty());
    }

    /* The producers are untouched by the stop: the intake's subscriptions are what ended. */
    intake.stop();
    bus->publish(message);
    bus->drain().wait();
    {
        std::scoped_lock lock(capture->mu);
        REQUIRE(capture->requests.size() == 2);
    }
    subscription.cancel();
}
