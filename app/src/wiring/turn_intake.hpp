/** @file turn_intake.hpp TurnIntake — the one translation from a producer's event into the turn's request */

#ifndef APP_SRC_WIRING_TURN_INTAKE_HPP
#define APP_SRC_WIRING_TURN_INTAKE_HPP

#include <aw/tobus/event_bus.hpp>
#include <aw/tobus/subscription.hpp>

#include <memory>
#include <optional>

namespace aw::smlq_sfw::app::wiring {

/* What turns the bus's producers into Brain's one request: the channel's accepted message and the engine's approved
   intent each become one `core::events::TurnRequestEvent` (the translation is `core::events::request_for`, beside the
   event), so one handler and one lane serve every trigger. It owns two subscriptions and nothing else — the graph
   builds it, the runtime cancels it once no publisher is left and before the bus is drained, so a request it publishes
   is delivered while the turn's handler still exists. */
class TurnIntake final {
public:
    /* Subscribes both translations. Nothing is delivered before the bus publishes; a request that arrives before
       Brain's handler subscribed would have no consumer, which is why the graph is built and started in that order. */
    explicit TurnIntake(std::shared_ptr<aw::tobus::IEventBus> bus);

    /* Unsubscribes both. A translation already in flight finishes — the bus's drain() is what waits for it — and
       nothing new is taken. Idempotent. */
    void stop();

private:
    std::optional<aw::tobus::Subscription> messages_;
    std::optional<aw::tobus::Subscription> intents_;
};

} // namespace aw::smlq_sfw::app::wiring

#endif // APP_SRC_WIRING_TURN_INTAKE_HPP
