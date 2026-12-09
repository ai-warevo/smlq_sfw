/** @file retention.hpp RetentionJob and next_daily_run — the nightly 03:00 local cleanup of old messages */

#ifndef APP_SRC_WIRING_RETENTION_HPP
#define APP_SRC_WIRING_RETENTION_HPP

#include "core/storage/memory_store.hpp"

#include "platform/local_time.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tpl/threading/tasks/detail/cancelable_sleep_awaiter.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace aw::smlq_sfw::app::wiring {

/* The host's calendar, injected: the production pair is platform::local_calendar / platform::local_time_to_unix, a
   test hands in a fixed zone. */
using local_calendar_fn = std::function<std::optional<platform::LocalCalendar>(std::int64_t)>;
using local_to_unix_fn = std::function<std::optional<std::int64_t>(const platform::LocalCalendar&)>;
using system_clock_fn = std::function<std::chrono::system_clock::time_point()>;
/* The sleeper, so a test never waits. The production one is aw::tpl's async_sleep. */
using retention_sleep_fn = std::function<aw::tpl::threading::tasks::detail::CancelableSleepAwaiter(
    std::chrono::milliseconds, aw::tpl::threading::CancellationToken)>;

/* The next local `hour:00` after `now`, on the host's own calendar. A host whose zone cannot be resolved gets
   `now + 24 h` (one late cleanup, then another try) rather than a wrong instant. */
[[nodiscard]] std::chrono::system_clock::time_point next_daily_run(std::chrono::system_clock::time_point now, int hour,
                                                                   const local_calendar_fn& local,
                                                                   const local_to_unix_fn& to_unix);

/* Deletes messages older than `retention_days` once a day, at local 03:00, on the injected clock and sleeper. The
   loop is cancelled at shutdown (`async_sleep` throws) and holds no thread of its own. */
class RetentionJob {
public:
    RetentionJob(std::shared_ptr<core::IMemoryStore> store, int retention_days, system_clock_fn now,
                 local_calendar_fn local, local_to_unix_fn to_unix, retention_sleep_fn sleep);

    /* Runs until `cancel` fires. The first cleanup is the next 03:00, not at start. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<void> run(aw::tpl::threading::CancellationToken cancel);

private:
    std::shared_ptr<core::IMemoryStore> store_;
    int retention_days_;
    system_clock_fn now_;
    local_calendar_fn local_;
    local_to_unix_fn to_unix_;
    retention_sleep_fn sleep_;
};

} // namespace aw::smlq_sfw::app::wiring

#endif // APP_SRC_WIRING_RETENTION_HPP
