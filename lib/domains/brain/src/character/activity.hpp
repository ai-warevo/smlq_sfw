/** @file activity.hpp ActivityEngine — the one implementation of IActivityEngine, private to the domain's src/ */

#ifndef BRAIN_SRC_CHARACTER_ACTIVITY_HPP
#define BRAIN_SRC_CHARACTER_ACTIVITY_HPP

/* The app and the turn pipeline hold the interface, so the derived state has one owner and a test can drive the real
   engine over a fixed calendar and clock without waiting for the night. */

#include "brain/activity.hpp"

#include <chrono>
#include <memory>
#include <optional>

namespace aw::smlq_sfw::brain {

/** The derived state: the shared night first, then the chat's own conversation, `idle` otherwise. */
class ActivityEngine final : public IActivityEngine {
public:
    ActivityEngine(QuietHours quiet_hours, std::chrono::minutes chatting_window,
                   std::shared_ptr<core::ITelemetry> telemetry, local_calendar_fn local);

    [[nodiscard]] ActivityState state(core::ChatId chat_id, std::chrono::system_clock::time_point now,
                                      std::optional<core::Timestamp> last_inbound_at) const override;

private:
    /* The answer, recorded once: the log line and the counter name the same state. */
    [[nodiscard]] ActivityState answer(core::ChatId chat_id, ActivityState state) const;

    QuietHours quiet_hours_;
    std::chrono::minutes window_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    local_calendar_fn local_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_CHARACTER_ACTIVITY_HPP
