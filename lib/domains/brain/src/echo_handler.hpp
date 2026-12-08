/** @file echo_handler.hpp Alpha 1's rule: typing + natural delay + "Echo: " reply — the tests' fixture since Alpha
    2, added by no production factory */

#ifndef BRAIN_SRC_ECHO_HANDLER_HPP
#define BRAIN_SRC_ECHO_HANDLER_HPP
/* Private to brain; hand-written guard because llvm-header-guard only derives guards from include/ paths. */

#include "brain/echo_delay.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "brain/handler.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <memory>

namespace aw::smlq_sfw::brain {

/* Alpha 1's whole business rule: acknowledge a message with the typing indicator, wait a natural-feeling delay,
   echo it back as a reply. Every collaborator is injected so the rig in test_echo can drive it in milliseconds:
   a zero-delay policy, a no-op sleeper and a fake clock. The runner around it handles subscription, spawning,
   cancellation checks and exceptions; this class is only the rule. */
class EchoHandler final : public Handler<core::channel::MessageReceivedEvent> {
public:
    EchoHandler(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
                std::shared_ptr<EchoDelayPolicy> delay_policy, sleep_fn sleep, steady_clock_fn clock = {})
        : bus_(std::move(bus)),
          telemetry_(std::move(telemetry)),
          delay_policy_(std::move(delay_policy)),
          sleep_(std::move(sleep)),
          clock_(std::move(clock)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(core::channel::MessageReceivedEvent evt,
                                                               aw::tpl::threading::CancellationToken cancel) override;

private:
    [[nodiscard]] std::chrono::steady_clock::time_point now() const {
        return clock_ ? clock_() : std::chrono::steady_clock::now();
    }

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::shared_ptr<EchoDelayPolicy> delay_policy_;
    sleep_fn sleep_;
    steady_clock_fn clock_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_ECHO_HANDLER_HPP
