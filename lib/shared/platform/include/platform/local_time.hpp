/** @file local_time.hpp local_calendar / local_time_to_unix — the host's civil time */

#ifndef PLATFORM_LOCAL_TIME_HPP
#define PLATFORM_LOCAL_TIME_HPP

/* The host's time zone, for the one thing the process schedules by the operator's clock: the nightly memory
   cleanup at local 03:00. libc++ 22 exposes no `std::chrono` time-zone database, so the conversion lives where the
   OS's own calendar does — one twin per host, like every platform primitive. */

#include <cstdint>
#include <optional>

namespace aw::smlq_sfw::platform {

/* One instant as the host's calendar reads it. Month and day are 1-based, as a person writes them. */
struct LocalCalendar {
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
};

/* The local civil time of a Unix instant; empty when the host cannot resolve its zone. */
[[nodiscard]] std::optional<LocalCalendar> local_calendar(std::int64_t unix_seconds) noexcept;

/* The Unix instant of local civil time, with the host's own daylight-saving rule. Empty when the fields name no
   instant; `-1` is both the C API's error and, in some zones, 1969-12-31T23:59:59, which no caller schedules. */
[[nodiscard]] std::optional<std::int64_t> local_time_to_unix(const LocalCalendar& local) noexcept;

} // namespace aw::smlq_sfw::platform

#endif // PLATFORM_LOCAL_TIME_HPP
