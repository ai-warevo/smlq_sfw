/** @file deferred_scheduler.hpp DeferredTurnScheduler — the 60-second tick behind create_deferred_turn_scheduler */

#ifndef BRAIN_SRC_TURN_DEFERRED_SCHEDULER_HPP
#define BRAIN_SRC_TURN_DEFERRED_SCHEDULER_HPP

/* The one implementation of IDeferredTurnScheduler, private to the domain's src/: the app holds the interface, and a
   test drives `tick()` directly, so it never has to wait a minute to see a due row resumed. */

#include "brain/deferred.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <vector>

namespace aw::smlq_sfw::brain {

/** The tick: what is due at one instant, grouped by chat — dropped as stale or old, or published as one turn. */
class DeferredTurnScheduler final : public IDeferredTurnScheduler {
public:
    DeferredTurnScheduler(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::IDeferredTurnStore> deferred,
                          std::shared_ptr<core::IMemoryStore> memory, std::shared_ptr<core::ITelemetry> telemetry,
                          core::PresenceConfig presence, wall_clock_fn now, std::function<core::TraceId()> trace_id,
                          sleep_fn sleep);

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> run(aw::tpl::threading::CancellationToken cancel) override;

    /* One pass at `now`: reads the due rows, and for each chat expires, supersedes or publishes. `trace` is the tick's
       own — every row and store call it reports belongs to it. A store failure keeps the rows for the next tick:
       deciding a publish on a queue that did not move is how a turn gets answered twice. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<void> tick(core::TraceId trace,
                                                             std::chrono::system_clock::time_point now);

private:
    /* One chat's due rows: the newest stored message decides what is stale, the age bound what is expired, and the
       rest becomes the turn. The rows are removed in one transaction before the turn is published. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<void> resume_chat(core::TraceId tick_trace,
                                                                    std::vector<core::DeferredTurn> rows,
                                                                    std::chrono::system_clock::time_point now);

    /* The gauge after the pass; a failed read is one Warn and one `failed`, and the gauge keeps its last value. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<void> report_pending(core::TraceId trace);

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::IDeferredTurnStore> deferred_;
    /* What a due row is compared against: the chat's newest stored message, which is how a row a later message made
       stale is told from one that is simply the newest of its burst. */
    std::shared_ptr<core::IMemoryStore> memory_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    core::PresenceConfig presence_;
    wall_clock_fn now_;
    std::function<core::TraceId()> trace_id_;
    sleep_fn sleep_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_TURN_DEFERRED_SCHEDULER_HPP
