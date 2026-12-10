/** @file deferred.hpp IDeferredTurnScheduler, kDeferredTick, create_deferred_turn_scheduler — the tick that answers the
    messages the sleep gate stored */

#ifndef BRAIN_DEFERRED_HPP
#define BRAIN_DEFERRED_HPP

/* Presence's other half: the sleep gate writes a message it cannot answer to the deferred queue, and this engine is
   what reads the queue back when the window ends. It is a producer like the proactive engine — it publishes one
   `TurnRequestEvent{trigger=deferred}` per chat and subscribes to nothing — so the app owns its coroutine and cancels it
   at shutdown, before Brain's lane stops.

   Nothing here reads the clock, the calendar or a generator of its own: the composition root passes the wall clock, the
   trace-id source (a resumed turn is a new turn and gets a fresh trace) and the sleeper. The night is not this header's
   either — the due time was fixed by the gate that stored the row; this only asks what is due. */

#include "brain/proactive.hpp"
#include "core/config/presence.hpp"
#include "core/events/turn.hpp"
#include "core/storage/deferred_turn_store.hpp"
#include "core/storage/memory_store.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/trace_id.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <functional>
#include <memory>

namespace aw::smlq_sfw::brain {

/* How often the queue is read. A constant, not a setting: a minute of lateness on a message that waited all night is
   the difference between one tick and two, and an operator who has to set it has one more number to get wrong. */
inline constexpr std::chrono::seconds kDeferredTick{60};

/* The app's handle on the queue's tick. The loop is cancelled at shutdown beside the proactive engine's and the
   retention job's; a tick that is publishing when the cancellation lands finishes, so the turn it published is served
   by a lane that is still running. */
class IDeferredTurnScheduler {
public:
    virtual ~IDeferredTurnScheduler() = default;

    /* Reads the due rows every kDeferredTick until `cancel` fires. The first read is at start, not one period in: a
       restart must resume what the previous process left in the queue. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<void> run(aw::tpl::threading::CancellationToken cancel) = 0;
};

/** Creates the production tick over the queue, the bus and the injected clock, sleeper and trace-id source. `memory`
 *  is the conversation store the tick asks whether a newer message of the chat made a due row stale. */
[[nodiscard]] std::unique_ptr<IDeferredTurnScheduler> create_deferred_turn_scheduler(
    std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::IDeferredTurnStore> deferred,
    std::shared_ptr<core::IMemoryStore> memory, std::shared_ptr<core::ITelemetry> telemetry,
    core::PresenceConfig presence, wall_clock_fn now, std::function<core::TraceId()> trace_id, sleep_fn sleep);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_DEFERRED_HPP
