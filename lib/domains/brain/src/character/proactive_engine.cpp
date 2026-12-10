/** @file proactive_engine.cpp ProactivePolicy's four bounds, ProactiveEngine's tick and loop, and the factory */

#include "character/proactive_engine.hpp"

#include "core/events/proactive.hpp"
#include "core/telemetry/itelemetry.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>

#include <chrono>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

ProactivePolicy::ProactivePolicy(core::ProactiveConfig config, core::QuietHoursConfig quiet_hours)
    : config_(config),
      quiet_hours_(quiet_hours) {}

ProactiveRefusal ProactivePolicy::refuse(core::ChatId chat_id, std::chrono::system_clock::time_point now,
                                         const platform::LocalCalendar& local) {
    /* The order is the operator's: the switch first, then the owner's override of night, then the two budgets. A tick
       that violates two of them is counted as the first, so the series answer "what is the first bound that stops
       her" rather than an arbitrary pick. */
    if (!config_.enabled) return core::ProactiveSuppression::disabled;
    if (!config_.ignore_quiet_hours && quiet(local)) return core::ProactiveSuppression::quiet_hours;

    auto& record = records_[chat_id];
    /* A duration, not a calendar day: the six hours run from the moment the last intent went out, and a clock that
       moved backwards counts as no time passed rather than a negative wait. */
    if (now - record.last < std::chrono::hours{config_.cooldown_hours}) return core::ProactiveSuppression::cooldown;
    /* The budget is the local day's, which is why the calendar is asked here and not the epoch: two writes before
       midnight and one after it are three different days to the operator who is awake for all of them. */
    const int today = day_key(local);
    const int written = record.day == today ? record.written : 0;
    if (written >= config_.daily_budget) return core::ProactiveSuppression::daily_budget;

    /* Allowed, and recorded: this occurrence is the chat's, whether or not the turn that follows is sent. */
    record.last = now;
    record.day = today;
    record.written = written + 1;
    return std::nullopt;
}

bool ProactivePolicy::quiet(const platform::LocalCalendar& local) const noexcept {
    const auto minute = static_cast<std::uint16_t>((local.hour * 60) + local.minute);
    const auto start = quiet_hours_.start_minute;
    const auto end = quiet_hours_.end_minute;
    /* Half-open [start, end): 22:00 is night and 08:00 is morning, and the default window wraps midnight — which is
       the union of "at or after start" and "before end". Equal ends are refused by the loader, so the first branch
       never describes an empty window. */
    return start <= end ? (minute >= start && minute < end) : (minute >= start || minute < end);
}

int ProactivePolicy::day_key(const platform::LocalCalendar& local) noexcept {
    return ((local.year * 10000) + (local.month * 100)) + local.day;
}

ProactiveEngine::ProactiveEngine(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
                                 std::shared_ptr<ProactivePolicy> policy, core::ChatId owner_chat_id, wall_clock_fn now,
                                 sleep_fn sleep, std::function<core::TraceId()> trace_id, local_calendar_fn local)
    : bus_(std::move(bus)),
      telemetry_(std::move(telemetry)),
      policy_(std::move(policy)),
      owner_chat_id_(owner_chat_id),
      now_(std::move(now)),
      sleep_(std::move(sleep)),
      trace_id_(std::move(trace_id)),
      local_(std::move(local)) {}

bool ProactiveEngine::tick(std::chrono::system_clock::time_point now) {
    const auto trace_id = trace_id_();
    telemetry_->proactive_attempt();

    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    const auto local = local_(seconds);
    if (!local) {
        /* Without the host's zone neither the night nor the day can be told, and a message at 03:00 is the worse
           mistake of the two: the tick is refused as if it were night, and counted by the same reason. */
        tel::Warn("proactive: no local calendar for now — writing nothing this tick trace_id={}", trace_id);
        telemetry_->proactive_suppressed(core::ProactiveSuppression::quiet_hours);
        return false;
    }
    if (const auto refusal = policy_->refuse(owner_chat_id_, now, *local); refusal) {
        /* The trigger and the reason, never a generated text: there is none yet, and there never will be on this
           line. */
        tel::Debug("proactive: suppressed trace_id={} chat_id={} trigger=timer reason={}", trace_id, owner_chat_id_,
                   core::proactive_suppression_name(*refusal));
        telemetry_->proactive_suppressed(*refusal);
        return false;
    }

    /* The due time is epoch seconds: a log reader sorts by one number, and core::Timestamp carries no formatter. */
    const auto due_at = std::chrono::time_point_cast<core::Timestamp::duration>(now);
    ++sequence_;
    bus_->publish(core::events::ProactiveIntentEvent{trace_id, owner_chat_id_, sequence_,
                                                     core::events::ProactiveTrigger::timer, due_at});
    tel::Info("proactive: intent trace_id={} chat_id={} sequence={} trigger=timer due_at={}", trace_id, owner_chat_id_,
              sequence_, std::chrono::duration_cast<std::chrono::seconds>(due_at.time_since_epoch()).count());
    return true;
}

aw::tpl::threading::tasks::Task<void> ProactiveEngine::run(aw::tpl::threading::CancellationToken cancel) {
    while (true) {
        /* The wait comes first: the bot has just started, and nothing in an initiative feature is due at start. */
        try {
            co_await sleep_(kProactiveTick, cancel);
        } catch (const aw::tpl::OperationCanceledException&) {
            co_return;
        }
        tick(now_());
    }
}

std::unique_ptr<IProactiveEngine>
create_proactive_engine(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
                        std::shared_ptr<ProactivePolicy> policy, core::ChatId owner_chat_id, wall_clock_fn now,
                        sleep_fn sleep, std::function<core::TraceId()> trace_id, local_calendar_fn local) {
    return std::make_unique<ProactiveEngine>(std::move(bus), std::move(telemetry), std::move(policy), owner_chat_id,
                                             std::move(now), std::move(sleep), std::move(trace_id), std::move(local));
}

} // namespace aw::smlq_sfw::brain
