#ifndef BRAIN_ORCHESTRATOR_HPP
#define BRAIN_ORCHESTRATOR_HPP

#include "core/channel/events.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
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
    explicit Orchestrator(std::shared_ptr<aw::tobus::IEventBus> bus);
    ~Orchestrator() = default;

    void start();
    void stop();

private:
    /* Takes evt by value — the tobus reference is only valid during the subscriber callback */
    aw::tpl::threading::tasks::Task<void> echo_task(core::channel::MessageReceivedEvent evt);

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    /* RAII subscription handle — destroyed on stop() */
    std::optional<aw::tobus::Subscription> subscription_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_ORCHESTRATOR_HPP
