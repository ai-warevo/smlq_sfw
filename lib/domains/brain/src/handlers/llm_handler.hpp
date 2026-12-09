/** @file llm_handler.hpp The reply rule: one burst, the typing indicator, the presence pause, the recall query and
    search, the bounded prompt, ILLMClient::generate, the reply or the fallback, the llm_* and recall metrics */

#ifndef BRAIN_SRC_LLM_HANDLER_HPP
#define BRAIN_SRC_LLM_HANDLER_HPP
/* Private to brain; hand-written guard because llvm-header-guard only derives guards from include/ paths. */

#include "brain/echo_delay.hpp"
#include "brain/handler.hpp"
#include "brain/prompt_builder.hpp"
#include "core/events/channel.hpp"
#include "core/llm/illm_client.hpp"
#include "core/storage/memory_store.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <deque>
#include <memory>
#include <string>

namespace aw::smlq_sfw::brain {

/* The reply rule: one chat's waiting batch is answered once. It acknowledges with the typing indicator, keeps the
   Alpha 1 presence pause (once for the burst), reads the newest stored window, embeds the last three turns, searches
   the chat for the older ones that are similar, builds the bounded prompt and asks the model once; the last message
   is what the reply answers and the earlier ones are context. A generation that fails after its retries still
   answers — the fixed fallback, never silence. Every collaborator is injected; a failed history read answers from
   the system text and the burst alone, and a failed embed or search answers without the older excerpts. */
class LlmHandler final : public Handler<core::channel::MessageReceivedEvent> {
public:
    LlmHandler(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
               std::shared_ptr<core::llm::ILLMClient> llm, std::shared_ptr<core::IMemoryStore> memory,
               std::shared_ptr<IPromptBuilder> prompt, std::shared_ptr<EchoDelayPolicy> delay_policy, sleep_fn sleep,
               std::string system_prompt, steady_clock_fn clock)
        : bus_(std::move(bus)),
          telemetry_(std::move(telemetry)),
          llm_(std::move(llm)),
          memory_(std::move(memory)),
          prompt_(std::move(prompt)),
          delay_policy_(std::move(delay_policy)),
          sleep_(std::move(sleep)),
          system_prompt_(std::move(system_prompt)),
          clock_(std::move(clock)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> handle(core::channel::MessageReceivedEvent evt,
                                                               aw::tpl::threading::CancellationToken cancel) override;
    [[nodiscard]] aw::tpl::threading::tasks::Task<void>
    handle_batch(std::deque<core::channel::MessageReceivedEvent> batch,
                 aw::tpl::threading::CancellationToken cancel) override;

    /* What the husband reads when the model could not be reached. */
    static constexpr std::string_view kFallbackReply = "Извини, сейчас не могу ответить. Попробуй чуть позже.";

private:
    [[nodiscard]] std::chrono::steady_clock::time_point now() const { return clock_(); }

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::shared_ptr<core::llm::ILLMClient> llm_;
    std::shared_ptr<core::IMemoryStore> memory_;
    std::shared_ptr<IPromptBuilder> prompt_;
    std::shared_ptr<EchoDelayPolicy> delay_policy_;
    sleep_fn sleep_;
    std::string system_prompt_;
    steady_clock_fn clock_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_LLM_HANDLER_HPP
