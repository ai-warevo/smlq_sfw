/** @file turn_intake.cpp The two producers' events turned into the one turn request */

#include "wiring/turn_intake.hpp"

#include "core/events/channel.hpp"
#include "core/events/proactive.hpp"
#include "core/events/turn.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <utility>

namespace aw::smlq_sfw::app::wiring {

TurnIntake::TurnIntake(std::shared_ptr<aw::tobus::IEventBus> bus) {
    /* Each translation is one publish and never suspends: the delivery returns as soon as the request is on the bus,
       which is what keeps the channel's and the engine's own delivery frames short. The bus is captured, not kept as a
       member, because the subscription is the only thing this class owns. */
    messages_ = bus->subscribe<core::channel::MessageReceivedEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [bus](core::channel::MessageReceivedEvent message) -> aw::tpl::threading::tasks::Task<void> {
            bus->publish(core::events::request_for(message));
            co_return;
        });
    intents_ = bus->subscribe<core::events::ProactiveIntentEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [bus](core::events::ProactiveIntentEvent intent) -> aw::tpl::threading::tasks::Task<void> {
            bus->publish(core::events::request_for(intent));
            co_return;
        });
}

void TurnIntake::stop() {
    messages_.reset();
    intents_.reset();
}

} // namespace aw::smlq_sfw::app::wiring
