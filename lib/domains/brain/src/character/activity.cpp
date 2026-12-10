/** @file activity.cpp QuietHours' one window, ActivityEngine's three answers and the factory over them */

#include "character/activity.hpp"

#include "telemetry/logger.hpp"

#include <chrono>
#include <cstdint>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

QuietHours::QuietHours(core::QuietHoursConfig config)
    : config_(config) {}

bool QuietHours::contains(std::uint16_t minute_of_day) const noexcept {
    const auto start = config_.start_minute;
    const auto end = config_.end_minute;
    /* Half-open [start, end): 22:00 is night and 08:00 is morning, and the default window wraps midnight — which is
       the union of "at or after start" and "before end". Equal ends are refused by the loader, so the first branch
       never describes an empty window. */
    return start <= end ? (minute_of_day >= start && minute_of_day < end)
                        : (minute_of_day >= start || minute_of_day < end);
}

ActivityEngine::ActivityEngine(QuietHours quiet_hours, std::chrono::minutes chatting_window,
                               std::shared_ptr<core::ITelemetry> telemetry, local_calendar_fn local)
    : quiet_hours_(quiet_hours),
      window_(chatting_window),
      telemetry_(std::move(telemetry)),
      local_(std::move(local)) {}

ActivityState ActivityEngine::state(core::ChatId chat_id, std::chrono::system_clock::time_point now,
                                    std::optional<core::Timestamp> last_inbound_at) const {
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    const auto local = local_(seconds);
    if (!local) {
        /* Without the host's zone the night cannot be told from the day, and a message at 03:00 is the worse mistake
           of the two: the chat reads as `sleeping`, the same side the proactive tick takes when the same read fails. */
        tel::Warn("activity: no local calendar for now — treating the chat as sleeping chat_id={}", chat_id);
        return answer(chat_id, ActivityState::sleeping);
    }
    const auto minute = static_cast<std::uint16_t>((local->hour * 60) + local->minute);
    if (quiet_hours_.contains(minute)) return answer(chat_id, ActivityState::sleeping);
    /* Half-open, like every other window in the phase: a message exactly `chatting_window_min` old is not a
       conversation any more. A message dated after `now` counts as recent. */
    if (last_inbound_at && now - *last_inbound_at < window_) return answer(chat_id, ActivityState::chatting);
    return answer(chat_id, ActivityState::idle);
}

std::optional<core::Timestamp> next_quiet_end(core::QuietHoursConfig quiet_hours,
                                              std::chrono::system_clock::time_point now, const local_calendar_fn& local,
                                              const local_to_unix_fn& to_unix) {
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    const auto local_now = local(seconds);
    if (!local_now) return std::nullopt;
    /* Today's end of the window, on the host's own calendar: the fields carry into tomorrow through mktime's own
       normalisation, which is what makes the wrap and a month end one line instead of arithmetic that DST breaks. */
    platform::LocalCalendar target = *local_now;
    target.hour = static_cast<int>(quiet_hours.end_minute) / 60;
    target.minute = static_cast<int>(quiet_hours.end_minute) % 60;
    target.second = 0;
    const auto today = to_unix(target);
    if (!today) return std::nullopt;
    auto at = std::chrono::system_clock::time_point{std::chrono::seconds{*today}};
    if (at <= now) {
        target.day += 1;
        const auto tomorrow = to_unix(target);
        if (!tomorrow) return std::nullopt;
        at = std::chrono::system_clock::time_point{std::chrono::seconds{*tomorrow}};
    }
    return std::chrono::time_point_cast<core::Timestamp::duration>(at);
}

ActivityState ActivityEngine::answer(core::ChatId chat_id, ActivityState state) const {
    /* The state and the chat, never a message's text: the state is about the room, not about what was said in it. */
    tel::Debug("activity: state={} chat_id={}", core::activity_state_name(state), chat_id);
    telemetry_->activity_state(state);
    return state;
}

std::unique_ptr<IActivityEngine> create_activity_engine(core::QuietHoursConfig quiet_hours,
                                                        core::PresenceConfig presence,
                                                        std::shared_ptr<core::ITelemetry> telemetry,
                                                        local_calendar_fn local) {
    return std::make_unique<ActivityEngine>(QuietHours{quiet_hours}, std::chrono::minutes{presence.chatting_window_min},
                                            std::move(telemetry), std::move(local));
}

} // namespace aw::smlq_sfw::brain
