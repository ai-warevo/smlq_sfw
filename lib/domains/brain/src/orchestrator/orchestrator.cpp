/** @file orchestrator.cpp the registry: start()/stop() over the runner set; the production factory (LlmHandler
    only) */

#include "brain/orchestrator.hpp"

#include "brain/personality.hpp"
#include "handlers/llm_handler.hpp"
#include "prompt/budget_prompt_builder.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tobus/event_bus.hpp>

#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

Orchestrator::Orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry)
    : bus_(std::move(bus)),
      telemetry_(std::move(telemetry)) {}

Orchestrator::~Orchestrator() {
    stop();
}

void Orchestrator::add_runner(std::unique_ptr<HandlerBase> runner) {
    /* A running orchestrator would leave the new handler unsubscribed until the next start(), and a stopped one has
       no start() left: wire the set before starting it, and never after stopping it. */
    if (started_ || stopped_) {
        tel::Error("brain: add_handler after start() or stop() is ignored — handlers are wired before start()");
        return;
    }
    runners_.push_back(std::move(runner));
}

void Orchestrator::start() {
    if (stopped_) {
        tel::Error("brain: start() refused — a stopped orchestrator is terminal, build a new one");
        return;
    }
    if (started_) return;
    started_ = true;
    tel::Info("brain: starting orchestrator handlers={}", runners_.size());
    for (auto& runner : runners_)
        runner->start();
    tel::Info("brain: orchestrator started");
}

void Orchestrator::stop() {
    if (!started_) return;
    tel::Info("brain: stopping orchestrator");
    /* Every runner stops in the same order — unsubscribe, drain, cancel, join — so by the time the last one
       returns, every delivery has been served or declined and every spawned task has finished. One final drain:
       a handler may have published a command on its way out (an echo whose timer fired just before cancel), and
       that command must reach its consumer while the consumer still exists. */
    for (auto& runner : runners_)
        runner->stop();
    bus_->drain().wait();
    /* Cleared last, never first: a stop that fails part-way leaving `started_` true is retried by the destructor,
       whereas clearing it first would make the destructor skip the join and drop the group under a live lane. */
    started_ = false;
    stopped_ = true;
    tel::Info("brain: orchestrator stopped");
}

std::unique_ptr<Orchestrator> create_orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus,
                                                  std::shared_ptr<core::ITelemetry> telemetry,
                                                  std::shared_ptr<core::llm::ILLMClient> llm,
                                                  std::shared_ptr<core::IMemoryStore> memory, std::string system_prompt,
                                                  core::UserId husband_user_id, core::FactsConfig facts) {
    /* The production set, and the only place that knows the reply's policy, sleeper and prompt shape:
       NaturalEchoDelay, the real async_sleep, the real clock, the budgeted builder, the profile reader over the same
       store. Everything else is the orchestrator's business. The husband is the one sender whose waiting batch leaves
       first; an unset id (0) matches no sender, so nobody has priority. */
    auto personality = create_personality_engine(memory, telemetry, std::move(system_prompt));
    auto orchestrator = std::make_unique<Orchestrator>(bus, telemetry);
    orchestrator->add_handler<core::channel::MessageReceivedEvent>(
        std::make_unique<LlmHandler>(
            std::move(bus), std::move(telemetry), std::move(llm), std::move(memory),
            std::make_shared<BudgetPromptBuilder>(), std::move(personality), std::make_shared<NaturalEchoDelay>(),
            [](std::chrono::milliseconds d, aw::tpl::threading::CancellationToken t) {
                return aw::tpl::threading::tasks::async_sleep(d, t);
            },
            facts, husband_user_id, [] { return std::chrono::steady_clock::now(); }),
        /* limits */ {}, [husband = husband_user_id](const core::channel::MessageReceivedEvent& m) {
            return husband != 0 && m.message.sender_user_id == husband;
        });
    return orchestrator;
}

} // namespace aw::smlq_sfw::brain
