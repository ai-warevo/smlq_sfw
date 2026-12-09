/** @file local_time.cpp The POSIX half of local_time: localtime_r and mktime in the process's TZ. */

#include "platform/local_time.hpp"

#include <ctime>

namespace aw::smlq_sfw::platform {

std::optional<LocalCalendar> local_calendar(std::int64_t unix_seconds) noexcept {
    const auto seconds = static_cast<std::time_t>(unix_seconds);
    std::tm broken{};
    if (localtime_r(&seconds, &broken) == nullptr) return std::nullopt;
    return LocalCalendar{.year = broken.tm_year + 1900,
                         .month = broken.tm_mon + 1,
                         .day = broken.tm_mday,
                         .hour = broken.tm_hour,
                         .minute = broken.tm_min,
                         .second = broken.tm_sec};
}

std::optional<std::int64_t> local_time_to_unix(const LocalCalendar& local) noexcept {
    std::tm broken{};
    broken.tm_year = local.year - 1900;
    broken.tm_mon = local.month - 1;
    broken.tm_mday = local.day;
    broken.tm_hour = local.hour;
    broken.tm_min = local.minute;
    broken.tm_sec = local.second;
    broken.tm_isdst = -1; /* the host decides whether this local time is daylight-saving */
    const std::time_t seconds = std::mktime(&broken);
    if (seconds == static_cast<std::time_t>(-1)) return std::nullopt;
    return static_cast<std::int64_t>(seconds);
}

} // namespace aw::smlq_sfw::platform
