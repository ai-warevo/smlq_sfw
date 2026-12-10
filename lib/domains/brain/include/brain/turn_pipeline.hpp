/** @file turn_pipeline.hpp TurnTrigger, TurnInput, TurnResult, TurnPipeline — one turn's stages, from the burst to
    the reply and its two bounded tails */

#ifndef BRAIN_TURN_PIPELINE_HPP
#define BRAIN_TURN_PIPELINE_HPP

/* The reply's stages live here, not in its handler: an inbound burst today and a proactive or deferred turn from the
   later tasks run the same code, and a phase that adds a stage (tools, hearing, seeing, live replies) adds it once.
   A seam only Brain consumes, so it lives in the domain's public include and never in `core`. */

#include "brain/echo_delay.hpp"
#include "brain/handler.hpp"
#include "brain/mood.hpp"
#include "brain/personality.hpp"
#include "brain/prompt_builder.hpp"
#include "brain/prompt_source.hpp"
#include "character/reply_style.hpp"
#include "core/channel/message.hpp"
#include "core/config/facts.hpp"
#include "core/llm/illm_client.hpp"
#include "core/storage/memory_store.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::brain {

/* Where a turn came from: an inbound burst, a proactive intent, and (from task 134) a deferred one. Brain's own type for
   now — the intent carries its trigger on the bus — and task 134 moves it, with the trigger event, to
   `core/events/turn.hpp`. */
enum class TurnTrigger : std::uint8_t { inbound, proactive, deferred };

/* One turn as the pipeline receives it: the burst in the order it was said, the last message being what the reply
   answers and the earlier ones its context. `sequence` is the turn's ordering id within the chat — an inbound
   burst's is its last message id — which the runner uses from task 134; `trace_id` is the trace every stage and
   command carries. */
struct TurnInput {
    core::TraceId trace_id;
    core::ChatId chat_id{};
    core::MessageId sequence{};
    TurnTrigger trigger = TurnTrigger::inbound;
    std::vector<core::channel::IncomingMessage> current;
};

/* Why a turn stopped. Only `published` put a `SendMessageCommand` on the bus; the other three are what a proactive
   intent's handler records a suppression from — the reply's handler reads none of it. `cancelled` is a stop before the
   publish, `failed` a generation that could not answer and a trigger that takes no fallback, and `duplicate` a
   proactive turn that would repeat her own last message. */
enum class TurnOutcome : std::uint8_t { published, cancelled, failed, duplicate };

/* What a turn did. A turn that shutdown cancelled before its publish answers the default, `cancelled`. */
struct TurnResult {
    TurnOutcome outcome = TurnOutcome::cancelled;
};

/* One turn's stages: the typing indicator, the presence pause once for the turn, the newest stored window, the query
   embedding and the chat's similar older messages, the facts at or above `facts.min_confidence`, the approved profile
   and the chat's mood, the bounded prompt, one generation, the reply rendered by the injected `ReplyStyle` in the
   order the channel sends and the history keeps it, the publish, and the two bounded side calls that follow the
   reply — the fact extraction and the mood proposal. A reply whose generation fails after its retries still answers —
   the fixed fallback, never silence. Every collaborator is injected, and the same stages serve every trigger.

   A proactive turn is the same stages with nothing to answer: the prompt's last message is an instruction to write
   first rather than a burst, there is no reply-to, and the three gates that only an unrequested message needs apply —
   no fallback (a message saying she cannot answer answers nothing), no repeat of her own last message, and both tails
   skipped, because both read his words and he said nothing. Each of those is an outcome its handler records, and none
   is retried: a missed proactive message is not a backlog. */
class TurnPipeline final {
public:
    TurnPipeline(std::shared_ptr<aw::tobus::IEventBus> bus, std::shared_ptr<core::ITelemetry> telemetry,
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

    /* The turn, run to completion: everything the input needs is read here, the reply goes to the bus, and the two
       tails follow it on the same lane. A turn that shutdown cancelled before its publish answers `TurnResult{}`, and
       a proactive turn answers another outcome when one of its gates stopped it. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<TurnResult> run(TurnInput input,
                                                                  aw::tpl::threading::CancellationToken cancel);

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

#endif // BRAIN_TURN_PIPELINE_HPP
