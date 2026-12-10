/** @file retention.cpp next_daily_run and the cleanup loop */

#include "wiring/retention.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>

#include <chrono>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::app::wiring {

namespace {

constexpr int kRetentionHour = 3;
constexpr std::chrono::hours kOneDay{24};

std::chrono::system_clock::time_point fallback(std::chrono::system_clock::time_point now) {
    return now + kOneDay;
}

} // namespace

std::chrono::system_clock::time_point next_daily_run(std::chrono::system_clock::time_point now, int hour,
                                                     const local_calendar_fn& local, const local_to_unix_fn& to_unix) {
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    const auto local_now = local(seconds);
    if (!local_now) return fallback(now);

    auto target = *local_now;
    target.hour = hour;
    target.minute = 0;
    target.second = 0;
    const auto today = to_unix(target);
    if (!today) return fallback(now);
    const std::chrono::system_clock::time_point at_today{std::chrono::seconds{*today}};
    if (at_today > now) return at_today;

    /* The day after: the calendar field carries and the host's mktime normalises a month end. */
    auto tomorrow = target;
    tomorrow.day += 1;
    const auto next = to_unix(tomorrow);
    if (!next) return fallback(now);
    return std::chrono::system_clock::time_point{std::chrono::seconds{*next}};
}

RetentionJob::RetentionJob(std::shared_ptr<core::IMemoryStore> store, int retention_days, int trace_retention_days,
                           trace_prune_fn prune_traces, system_clock_fn now, local_calendar_fn local,
                           local_to_unix_fn to_unix, retention_sleep_fn sleep)
    : store_(std::move(store)),
      retention_days_(retention_days),
      trace_retention_days_(trace_retention_days),
      prune_traces_(std::move(prune_traces)),
      now_(std::move(now)),
      local_(std::move(local)),
      to_unix_(std::move(to_unix)),
      sleep_(std::move(sleep)) {}

aw::tpl::threading::tasks::Task<void> RetentionJob::run(aw::tpl::threading::CancellationToken cancel) {
    while (true) {
        const auto now = now_();
        const auto run_at = next_daily_run(now, kRetentionHour, local_, to_unix_);
        const auto wait = std::chrono::ceil<std::chrono::milliseconds>(run_at - now);
        try {
            co_await sleep_(wait, cancel);
        } catch (const aw::tpl::OperationCanceledException&) {
            co_return;
        }
        const auto woke = now_();
        const auto cutoff = std::chrono::floor<std::chrono::milliseconds>(woke - std::chrono::days{retention_days_});
        auto removed = co_await store_->remove_older_than(core::TraceId{}, cutoff);
        if (removed) {
            tel::Info("memory: retention removed={} older than {} days", *removed, retention_days_);
        }
        if (prune_traces_) {
            const auto trace_cutoff =
                std::chrono::floor<std::chrono::milliseconds>(woke - std::chrono::days{trace_retention_days_});
            auto traces = prune_traces_(trace_cutoff);
            if (traces) {
                tel::Info("trace: retention removed={} older than {} days", *traces, trace_retention_days_);
            } else {
                tel::Warn("trace: retention failed code={} — the journal keeps growing until the next run",
                          traces.error().code_name());
            }
        }
    }
}

} // namespace aw::smlq_sfw::app::wiring
