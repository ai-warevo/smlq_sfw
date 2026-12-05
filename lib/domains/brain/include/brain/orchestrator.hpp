#ifndef BRAIN_ORCHESTRATOR_HPP
#define BRAIN_ORCHESTRATOR_HPP

#include "brain/echo_delay.hpp"
#include "core/events/channel.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/cancellation_token_source.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>
#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/subscription.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>

namespace aw::smlq_sfw::brain {

namespace ch = aw::smlq_sfw::core::channel;

/* Steady clock for the processing-time observation; an empty function means the real steady clock. */
using steady_clock_fn = std::function<std::chrono::steady_clock::time_point()>;

/*
 * Orchestrator subscribes to tobus events and coordinates business logic.
 * Alpha 1: echo only. Alpha 2: LLM integration.
 *
 * Every collaborator is injected: nothing here is built or read globally. The composition root passes the
 * production set (NaturalEchoDelay, async_sleep, the real clock); tests pass a zero-delay policy, a no-op sleeper
 * and a fake clock, which is what makes the echo handler testable in milliseconds.
 */
class Orchestrator {
public:
    explicit Orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
                          std::shared_ptr<EchoDelayPolicy> delay_policy, sleep_fn sleep, steady_clock_fn clock = {});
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
    [[nodiscard]] std::chrono::steady_clock::time_point now() const;

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::shared_ptr<EchoDelayPolicy> delay_policy_;
    sleep_fn sleep_;
    steady_clock_fn clock_;
    /* RAII subscription handle — destroyed on stop() */
    std::optional<aw::tobus::Subscription> subscription_;
    aw::tpl::threading::CancellationTokenSource cancel_;
    /* Every echo_task lives here; stop() waits for it to empty before any member is destroyed */
    aw::tpl::threading::tasks::TaskGroup tasks_;
};

/** Creates the production Orchestrator: NaturalEchoDelay, async_sleep and the real steady clock — the set only
 *  this domain knows. The composition root calls it and never names the policy or the sleeper, exactly as it
 *  calls channel_tg::create_channel. Tests keep building the injected constructor by hand with fakes. */
[[nodiscard]] std::unique_ptr<Orchestrator> create_orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus,
                                                                std::shared_ptr<core::ITelemetry> telemetry);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_ORCHESTRATOR_HPP
