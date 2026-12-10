/** @file quiet_hours.hpp QuietHoursConfig — the one "night" the bot shares, as a window of local minutes */

#ifndef CORE_CONFIG_QUIET_HOURS_HPP
#define CORE_CONFIG_QUIET_HOURS_HPP

#include <cstdint>

namespace aw::smlq_sfw::core {

/* Minutes after local midnight, not a string: the two readers — the proactive policy now, the presence gate from task
   135 — compare the host's calendar against the numbers, and `22:00`/`08:00` in the file is an operator's way of
   writing them. The window is half-open, `start` included and `end` excluded, and it wraps midnight when start is the
   later of the two, which is why one object answers "is it night" for the whole product. */
struct QuietHoursConfig {
    std::uint16_t start_minute = 22U * 60U;
    std::uint16_t end_minute = 8U * 60U;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_QUIET_HOURS_HPP
