/** @file proactive.hpp IProactiveEngine, ProactivePolicy, create_proactive_engine — the bounds that decide when she
    writes first, and the tick that asks them */

#ifndef BRAIN_PROACTIVE_HPP
#define BRAIN_PROACTIVE_HPP

/* Initiative is what separates a companion from a responder, and it is also the fastest way to become spam. So the
   bounds live in one object rather than in the producers: a timer today and a later trigger ask the same
   `ProactivePolicy`, which is what keeps two of them from doubling the budget. The engine is a producer, not a bus
   handler — it publishes one `ProactiveIntentEvent` and subscribes to nothing — and Brain's handler set is what
   consumes that intent.

   Nothing here reads the clock, the host's zone or a generator of its own: the composition root passes the wall clock,
   the calendar (`platform::local_calendar` by default) and the trace-id source, and a test hands in fixed ones. */

#include "brain/echo_delay.hpp"
#include "core/config/proactive.hpp"
#include "core/config/quiet_hours.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/trace_id.hpp"
#include "core/types.hpp"

#include "platform/local_time.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>

namespace aw::smlq_sfw::brain {

/* How often the engine asks the one policy. One constant, so the tick, the tests and the documentation cannot
   disagree about it. */
inline constexpr std::chrono::seconds kProactiveTick{60};

/* The wall clock the engine reads; the composition root passes the real one, a test a hand-set one. */
using wall_clock_fn = std::function<std::chrono::system_clock::time_point()>;

/* The host's civil time, injected the same way: production is `platform::local_calendar`, a test a fixed zone. */
using local_calendar_fn = std::function<std::optional<platform::LocalCalendar>(std::int64_t)>;

/* The reason the owner's chat may not be written to now, or nothing when it may. A refusal is the ordinary answer —
   most ticks are refused — so it is a value the engine records, never an error. */
using ProactiveRefusal = std::optional<core::ProactiveSuppression>;

/* The bounds of writing first, and the little state they are measured against: per chat, the instant of its last
   proactive write and how many it has had in the current local calendar day. One object for every producer, and the
   one place a later trigger plugs into.

   `refuse()` records the write it allows, so the cooldown and the budget count from the moment the intent was
   published — not from when a message was delivered. That is deliberate: a suppressed intent is final for that
   occurrence, and a budget that gave the slot back would let a failing generation retry in a loop. Called from the one
   tick, so the record needs no lock. */
class ProactivePolicy {
public:
    ProactivePolicy(core::ProactiveConfig config, core::QuietHoursConfig quiet_hours);

    /* The decision for `chat_id` at `now`, whose local civil time is `local`. An allowed call is a written one. */
    [[nodiscard]] ProactiveRefusal refuse(core::ChatId chat_id, std::chrono::system_clock::time_point now,
                                          const platform::LocalCalendar& local);

private:
    /* One chat's budget. A zero `last` is the epoch: no chat has written at it, and every real `now` is more than any
       cooldown later, so the first tick is not refused for a cooldown. */
    struct Record {
        std::chrono::system_clock::time_point last;
        int day = 0;
        int written = 0;
    };

    [[nodiscard]] bool quiet(const platform::LocalCalendar& local) const noexcept;
    [[nodiscard]] static int day_key(const platform::LocalCalendar& local) noexcept;

    core::ProactiveConfig config_;
    core::QuietHoursConfig quiet_hours_;
    std::unordered_map<core::ChatId, Record> records_;
};

/* The app's handle on the engine: the run owns the loop and cancels it at shutdown, beside the retention job. The
   engine ticks whether or not `proactive.enabled` is set — the policy answers `disabled` and the counter says so, so
   there is one code path and no second place that knows the switch. */
class IProactiveEngine {
public:
    virtual ~IProactiveEngine() = default;

    /* Asks the policy every kProactiveTick until `cancel` fires. The first tick is one period in, not at start. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<void> run(aw::tpl::threading::CancellationToken cancel) = 0;
};

/** Creates the production engine over the policy, the bus and the injected clock, sleeper and trace-id source.
 *  `owner_chat_id` is the chat she writes first to — the husband's, whose private chat id is his user id, so the
 *  composition root passes `telegram.husband_user_id` — and `local` defaults to the host's own calendar. */
[[nodiscard]] std::unique_ptr<IProactiveEngine>
create_proactive_engine(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
                        std::shared_ptr<ProactivePolicy> policy, core::ChatId owner_chat_id, wall_clock_fn now,
                        sleep_fn sleep, std::function<core::TraceId()> trace_id,
                        local_calendar_fn local = platform::local_calendar);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_PROACTIVE_HPP
