#ifndef BRAIN_ORCHESTRATOR_HPP
#define BRAIN_ORCHESTRATOR_HPP

#include "core/channel/events.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/cancellation_token_source.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>
#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/subscription.hpp>

#include <memory>
#include <optional>

namespace aw::smlq_sfw::brain {

/*
 * Orchestrator subscribes to tobus events and coordinates business logic.
 * Alpha 1: echo only. Alpha 2: LLM integration.
 */
class Orchestrator {
public:
    explicit Orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus,
                          std::shared_ptr<core::ITelemetry> telemetry = std::make_shared<core::ITelemetry>());
    ~Orchestrator();
    Orchestrator(const Orchestrator&) = delete;
    Orchestrator& operator=(const Orchestrator&) = delete;

    void start();
    /* Unsubscribes, cancels in-flight tasks and blocks until they are gone; idempotent.
       No coroutine touches the Orchestrator once it returns. */
    void stop();

private:
    /* Takes evt by value — the tobus reference is only valid during the subscriber callback */
    aw::tpl::threading::tasks::Task<void> echo_task(core::channel::MessageReceivedEvent evt,
                                                    aw::tpl::threading::CancellationToken token);

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    /* RAII subscription handle — destroyed on stop() */
    std::optional<aw::tobus::Subscription> subscription_;
    aw::tpl::threading::CancellationTokenSource cancel_;
    /* Every echo_task lives here; stop() waits for it to empty before any member is destroyed */
    aw::tpl::threading::tasks::TaskGroup tasks_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_ORCHESTRATOR_HPP
