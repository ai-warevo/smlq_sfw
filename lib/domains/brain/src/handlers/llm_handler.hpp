/** @file llm_handler.hpp The reply rule: one burst, the typing indicator, the presence pause, the recall query and
    search, the facts the prompt carries, the approved profile, the bounded prompt, ILLMClient::generate, the reply or
    the fallback, the reply's rendered typos, the bounded fact extraction, the bounded mood proposal, the llm_*, recall,
    facts and mood metrics */

#ifndef BRAIN_SRC_LLM_HANDLER_HPP
#define BRAIN_SRC_LLM_HANDLER_HPP
/* Private to brain; hand-written guard because llvm-header-guard only derives guards from include/ paths. */

#include "brain/echo_delay.hpp"
#include "brain/handler.hpp"
#include "brain/mood.hpp"
#include "brain/personality.hpp"
#include "brain/prompt_builder.hpp"
#include "brain/prompt_source.hpp"
#include "character/reply_style.hpp"
#include "core/config/facts.hpp"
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
#include <string_view>

namespace aw::smlq_sfw::brain {

/* The reply rule: one chat's waiting batch is answered once. It acknowledges with the typing indicator, keeps the
   Alpha 1 presence pause (once for the burst), reads the newest stored window, embeds the last three turns, searches
   the chat for the older ones that are similar, reads the facts at or above `facts.min_confidence` and refreshes the
   approved profile, builds the bounded prompt and asks the model once; the last message is what the reply answers and
   the earlier ones are context. A generation that fails after its retries still answers — the fixed fallback, never
   silence. The reply goes out through the injected `ReplyStyle`, so what the channel sends is what the history keeps.
   Once the reply is published, the same client is asked twice more, each with a strict schema and a short bound of
   its own: which facts the burst stated, and how far the conversation moved her mood. The first answer only ever
   reaches the store, the second one only ever the engine's clamp, and neither changes the reply or the burst. Every
   collaborator is injected; a failed history read answers from the system text and the burst alone, and a failed
   embed, search, facts or profile read answers without what it would have added. */
class LlmHandler final : public Handler<core::channel::MessageReceivedEvent> {
public:
    LlmHandler(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
               std::shared_ptr<core::llm::ILLMClient> llm, std::shared_ptr<core::IMemoryStore> memory,
               std::shared_ptr<IPromptBuilder> prompt, std::shared_ptr<IPersonalityEngine> personality,
               std::shared_ptr<IMoodEngine> mood, std::shared_ptr<IPromptSource> prompt_source, ReplyStyle style,
               std::shared_ptr<EchoDelayPolicy> delay_policy, sleep_fn sleep, core::FactsConfig facts,
               core::UserId husband_user_id, steady_clock_fn clock)
        : bus_(std::move(bus)),
          telemetry_(std::move(telemetry)),
          llm_(std::move(llm)),
          memory_(std::move(memory)),
          prompt_(std::move(prompt)),
          personality_(std::move(personality)),
          mood_(std::move(mood)),
          prompt_source_(std::move(prompt_source)),
          style_(std::move(style)),
          delay_policy_(std::move(delay_policy)),
          sleep_(std::move(sleep)),
          facts_(facts),
          husband_user_id_(husband_user_id),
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

    /* The reply's own tail: one bounded generate over `burst` with the facts schema, then one upsert per accepted
       fact. A failed or refused answer is one Warn and one counter, and the reply is already published. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<void> extract_facts(core::TraceId trace, core::ChatId chat_id,
                                                                      core::MessageId message_id,
                                                                      std::string_view burst,
                                                                      aw::tpl::threading::CancellationToken cancel);

    /* The reply's second tail, after the facts: one bounded generate over the same burst with the mood schema, its
       answer parsed into a bounded signal and handed to the engine once. A failed, refused or cancelled answer is one
       Warn and one `mood_updates_total{label=error}`; the state and the reply stay as they were. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<void> update_mood(core::TraceId trace, core::ChatId chat_id,
                                                                    std::string_view burst,
                                                                    aw::tpl::threading::CancellationToken cancel);

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::shared_ptr<core::llm::ILLMClient> llm_;
    std::shared_ptr<core::IMemoryStore> memory_;
    std::shared_ptr<IPromptBuilder> prompt_;
    std::shared_ptr<IPersonalityEngine> personality_;
    /* What the second tail's proposal is handed to: the engine clamps it and owns the row. */
    std::shared_ptr<IMoodEngine> mood_;
    /* Read on every generation: the persona the config supplies, which a reload replaces in place. */
    std::shared_ptr<IPromptSource> prompt_source_;
    ReplyStyle style_;
    std::shared_ptr<EchoDelayPolicy> delay_policy_;
    sleep_fn sleep_;
    core::FactsConfig facts_;
    /* 0 is the documented unset value and matches no sender, so nobody's facts are extracted. */
    core::UserId husband_user_id_{};
    steady_clock_fn clock_;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_LLM_HANDLER_HPP
