/** @file orchestrator.hpp Orchestrator: owns the handlers and one ordered stop(); create_orchestrator */

#ifndef BRAIN_ORCHESTRATOR_HPP
#define BRAIN_ORCHESTRATOR_HPP

#include "brain/echo_delay.hpp"
#include "brain/handler.hpp"
#include "core/config/brain.hpp"
#include "core/config/facts.hpp"
#include "core/events/channel.hpp"
#include "core/llm/illm_client.hpp"
#include "core/storage/memory_store.hpp"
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
#include <string>
#include <vector>

namespace aw::smlq_sfw::brain {

/*
 * Orchestrator owns the handlers and their shared lifetime: one cancellation source and one task group for all of
 * them, so stop() is a single, ordered shutdown. It subscribes to nothing itself and holds no business rule —
 * Alpha 2's reply pipeline is LlmHandler, and it is not a method here. Handlers are injected; the composition
 * root (create_orchestrator) decides which ones make up the product.
 */
class Orchestrator {
public:
    /* `bus` is forwarded to each handler's runner, which is the one component that subscribes; `telemetry` is what
       the runners report their lane through. `handlers` may be empty for a test that wants the lifetime only. */
    Orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry);
    ~Orchestrator();
    Orchestrator(const Orchestrator&) = delete;
    Orchestrator& operator=(const Orchestrator&) = delete;

    /* Adds a handler before start(). The orchestrator takes ownership and binds it to the shared lifetime. The
        handler's work goes through one lane, ordered by `priority` between batches and bounded by `limits`. */
    template <class T>
    void add_handler(std::unique_ptr<Handler<T>> handler, HandlerLimits limits = {},
                     std::function<bool(const T&)> priority = {});

    /* Subscribes every handler. Idempotent while running. After stop() it is refused with an Error and nothing is
        resubscribed: a stopped orchestrator is terminal, and the root builds a new one for a new run (a handler's
        cancellation token is spent, so a restart would accept deliveries only to drop them). */
    void start();
    /* The shutdown order, which the composition root's sequence made load-bearing and test_orchestrator pins:
       unsubscribe all handlers, let deliveries in flight finish, cancel what they spawned, join it, then drain once
       more so commands published just before cancellation are delivered while their consumers still exist.
       Idempotent, and terminal: the stop is cleared only once the whole sequence ran, so a throw inside it cannot
       leave the destructor thinking the shutdown already happened. The root still drains again after this: the
       quiescence point is its decision, not Brain's. */
    void stop();

private:
    void add_runner(std::unique_ptr<HandlerBase> runner);

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::vector<std::unique_ptr<HandlerBase>> runners_;
    /* Declared after bus_ and runners_, so destroyed before them: every coroutine is joined by stop() first. */
    aw::tpl::threading::CancellationTokenSource cancel_;
    aw::tpl::threading::tasks::TaskGroup tasks_;
    bool started_{false};
    /* Once stop() ran the token is cancelled and the group is joined: there is nothing left to start. */
    bool stopped_{false};
};

/* `limits` bound the handler's work and `priority` decides between its waiting batches (HandlerLimits); the defaults
 *  are the production bound and no priority. */
template <class T>
void Orchestrator::add_handler(std::unique_ptr<Handler<T>> handler, HandlerLimits limits,
                               std::function<bool(const T&)> priority) {
    add_runner(std::make_unique<HandlerRunner<T>>(bus_, std::move(handler), cancel_, tasks_, telemetry_, limits,
                                                  std::move(priority)));
}

/** Creates the production Orchestrator with its production handler set — the reply path — wired with
 *  NaturalEchoDelay, async_sleep, the real clock and the budgeted prompt builder, the set only this domain knows.
 *  The composition root calls it and never names a handler, a policy, a sleeper or a builder. Tests build the
 *  Orchestrator themselves and add handlers with fakes. `system_prompt` is the personality text the reply is built
 *  on — `llm.system_prompt` from the config, which the composition root passes through untouched. `husband_user_id`
 *  is the one sender whose waiting batch leaves before any other's (0 = nobody); it is a value the root reads from
 *  config, not a collaborator. `facts` are the extraction's two switches the reply's tail reads; `brain` is the
 *  reply's own switch — whether it goes out with the character's typos — and the generator it needs is built here and
 *  nowhere else. `memory` is read-only as a conversation store here —
 *  the app's MemoryWriter is what stores the turns — and the fact store is the one thing a handler writes itself,
 *  because only the handler knows what the extraction accepted. */
[[nodiscard]] std::unique_ptr<Orchestrator> create_orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus,
                                                                std::shared_ptr<core::ITelemetry> telemetry,
                                                                std::shared_ptr<core::llm::ILLMClient> llm,
                                                                std::shared_ptr<core::IMemoryStore> memory,
                                                                std::string system_prompt, core::UserId husband_user_id,
                                                                core::FactsConfig facts, core::BrainConfig brain);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_ORCHESTRATOR_HPP
