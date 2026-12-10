/** @file activity.hpp IActivityEngine, ActivityState, QuietHours, create_activity_engine — the one answer to "can she
    answer now?" */

#ifndef BRAIN_ACTIVITY_HPP
#define BRAIN_ACTIVITY_HPP

/* Presence needs one verdict, not a flag per caller: the proactive policy asks it before writing first, and the turn's
   gate asks it about the chat it is about to write to. So the verdict is derived in one place from the injected local
   calendar, the instant the caller passes, the shared `quiet_hours` window and the chat's last inbound message, and
   nothing is stored — a row would need a migration and a consistency rule for a fact a clock already answers.

   There is no `busy`: a message from another chat already waits for Brain's one lane, so it can never run beside this
   turn and it is not a state of hers (RULE-BRAIN-01).
   `sleeping` wins over `chatting`: his message at 03:00 does not make her available, it waits. */

#include "core/config/presence.hpp"
#include "core/config/quiet_hours.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/types.hpp"

#include "platform/local_time.hpp"

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>

namespace aw::smlq_sfw::brain {

/* The host's civil time, injected: production is `platform::local_calendar`, a test a fixed zone. The one definition of
   the signature both the activity engine and the proactive engine take. */
using local_calendar_fn = std::function<std::optional<platform::LocalCalendar>(std::int64_t)>;

/* `core::ActivityState` is the metric's label enum, so it lives beside the interface that reports it; the state is
   consumed as `brain::ActivityState` inside this domain. */
using core::ActivityState;

/* The shared night as the state reads it: `start` is night, `end` is morning, and a window whose start is the later of
   the two wraps midnight. One object, because a second definition of "night" would drift from this one — the proactive
   policy and this engine used to hold two. */
class QuietHours {
public:
    explicit QuietHours(core::QuietHoursConfig config);

    /* `minute_of_day` is minutes after local midnight, 0..1439. */
    [[nodiscard]] bool contains(std::uint16_t minute_of_day) const noexcept;

private:
    core::QuietHoursConfig config_;
};

/* The verdict for one chat at one instant. `now` and `last_inbound_at` are the caller's — the tick's clock and the
   store's timestamp — because the caller already holds them and a second "now" here would be a second truth. A
   `last_inbound_at` in the future (a clock that moved between the read and this call) counts as recent. */
class IActivityEngine {
public:
    virtual ~IActivityEngine() = default;

    [[nodiscard]] virtual ActivityState state(core::ChatId chat_id, std::chrono::system_clock::time_point now,
                                              std::optional<core::Timestamp> last_inbound_at) const = 0;
};

/** Creates the production engine: the shared window, `presence.chatting_window_min` and the host's own calendar.
 *  Every answer is one `Debug` line naming the state and the chat and one `activity_state_total{state}` increment. */
[[nodiscard]] std::unique_ptr<IActivityEngine>
create_activity_engine(core::QuietHoursConfig quiet_hours, core::PresenceConfig presence,
                       std::shared_ptr<core::ITelemetry> telemetry, local_calendar_fn local = platform::local_calendar);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_ACTIVITY_HPP
