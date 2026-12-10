/** @file proactive_engine.hpp ProactiveEngine — the 60-second tick behind create_proactive_engine */

#ifndef BRAIN_SRC_CHARACTER_PROACTIVE_ENGINE_HPP
#define BRAIN_SRC_CHARACTER_PROACTIVE_ENGINE_HPP

/* The one implementation of IProactiveEngine, private to the domain's src/: the app holds the interface, and a test
   drives `tick()` directly, so it never has to wait a minute to see a decision. */

#include "brain/proactive.hpp"

#include "platform/local_time.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>

namespace aw::smlq_sfw::brain {

/** The tick: it asks the policy, and either publishes one `ProactiveIntentEvent` or records the refusal. */
class ProactiveEngine final : public IProactiveEngine {
public:
    ProactiveEngine(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
                    std::shared_ptr<ProactivePolicy> policy, core::ChatId owner_chat_id, wall_clock_fn now,
                    sleep_fn sleep, std::function<core::TraceId()> trace_id,
                    local_calendar_fn local = platform::local_calendar);

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> run(aw::tpl::threading::CancellationToken cancel) override;

    /* One moment, the whole decision: true when an intent was published, false when the tick was refused. A tick that
       cannot read the local calendar writes nothing — the night is the safe side of a zone it cannot resolve — and
       counts as `quiet_hours`. */
    bool tick(std::chrono::system_clock::time_point now);

private:
    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::shared_ptr<ProactivePolicy> policy_;
    core::ChatId owner_chat_id_{};
    wall_clock_fn now_;
    sleep_fn sleep_;
    std::function<core::TraceId()> trace_id_;
    local_calendar_fn local_;
    /* The chat's intent count, the turn's ordering id: a proactive turn has no message id of its own. Only the one
       tick touches it. */
    core::MessageId sequence_{};
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_CHARACTER_PROACTIVE_ENGINE_HPP
