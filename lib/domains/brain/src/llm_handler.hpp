/** @file llm_handler.hpp Alpha 2's rule: typing, the presence pause, ILLMClient::generate, the reply or the
    fallback, the llm_* metrics */

#ifndef BRAIN_SRC_LLM_HANDLER_HPP
#define BRAIN_SRC_LLM_HANDLER_HPP
/* Private to brain; hand-written guard because llvm-header-guard only derives guards from include/ paths. */

#include "brain/echo_delay.hpp"
#include "brain/handler.hpp"
#include "core/events/channel.hpp"
#include "core/llm/illm_client.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <memory>
#include <string>

namespace aw::smlq_sfw::brain {

/* Alpha 2's business rule: acknowledge with the typing indicator, keep the Alpha 1 presence pause, ask the LLM
   for a reply, and publish it. A generation that fails after its retries still answers — a short fallback, never
   silence — because the husband sees a question go unanswered otherwise. Every collaborator is injected; the
   prompt is the system text plus the message, and the recent-context window (todo/mvp_beta1.md) arrives with
   Beta 1's storage, since nothing persists a conversation yet. */
class LlmHandler final : public Handler<core::channel::MessageReceivedEvent> {
public:
    LlmHandler(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
               std::shared_ptr<core::llm::ILLMClient> llm, std::shared_ptr<EchoDelayPolicy> delay_policy,
               sleep_fn sleep, std::string system_prompt, steady_clock_fn clock)
        : bus_(std::move(bus)),
          telemetry_(std::move(telemetry)),
          llm_(std::move(llm)),
          delay_policy_(std::move(delay_policy)),
          sleep_(std::move(sleep)),
          system_prompt_(std::move(system_prompt)),
          clock_(std::move(clock)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(core::channel::MessageReceivedEvent evt,
                                                               aw::tpl::threading::CancellationToken cancel) override;

    /* What the husband reads when the model could not be reached. */
    static constexpr std::string_view kFallbackReply = "Извини, сейчас не могу ответить. Попробуй чуть позже.";

private:
    [[nodiscard]] std::chrono::steady_clock::time_point now() const { return clock_(); }

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::shared_ptr<core::llm::ILLMClient> llm_;
    std::shared_ptr<EchoDelayPolicy> delay_policy_;
    sleep_fn sleep_;
    std::string system_prompt_;
    steady_clock_fn clock_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_LLM_HANDLER_HPP
