/** @file llm_handler.cpp The reply rule: one burst, one typing indicator and presence pause, the query embedding and
    semantic search, the facts, the approved profile and the mood guidance the prompt carries, the bounded prompt, one
    generation, the reply rendered through the typo pass or the fallback, and the two bounded side calls that follow the
    published reply — the fact extraction and the mood proposal */

#include "handlers/llm_handler.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>

#include <fmt/core.h>
#include <fmt/ranges.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {
namespace {

/* The last turns before the current one, including it: how many the query embedding covers. Three is enough for a
   follow-up question to carry what it follows, and short enough that the embedding stays one short request. */
constexpr std::size_t kRecallQueryMessages = 3;

/* The text the semantic search embeds: the last few turns of the burst and the stored window, deduplicated by
   message id and joined chronologically. The store already has these messages; this only decides what the query is. */
std::string recall_query_text(const std::vector<core::MemoryMessage>& history,
                              const std::deque<core::channel::MessageReceivedEvent>& batch) {
    struct Entry {
        core::Timestamp at;
        core::MessageId id;
        std::string_view text;
    };
    std::vector<Entry> entries;
    entries.reserve(history.size() + batch.size());
    for (const auto& message : history)
        entries.push_back({message.created_at, message.message_id, message.text});
    for (const auto& evt : batch)
        entries.push_back({evt.message.received_at, evt.message.message_id, evt.message.text});
    std::ranges::sort(entries, [](const Entry& left, const Entry& right) {
        if (left.at != right.at) return left.at < right.at;
        return left.id < right.id;
    });
    /* Newest first while picking, so the burst is what the query is about; the join puts them back in order. */
    std::vector<const Entry*> picked;
    std::vector<core::MessageId> seen;
    for (auto entry = entries.rbegin(); entry != entries.rend() && picked.size() < kRecallQueryMessages; ++entry) {
        if (entry->text.empty() || std::ranges::find(seen, entry->id) != seen.end()) continue;
        seen.push_back(entry->id);
        picked.push_back(&*entry);
    }
    std::string query;
    for (const auto* entry : picked | std::views::reverse) {
        if (!query.empty()) query += '\n';
        query += entry->text;
    }
    return query;
}

/* `llm_unavailable` and any code outside the `ILLMClient` contract (ARCHITECTURE § Event Flow) both mean that no
   usable reply arrived, which is what the label already says. */
core::LlmStatus llm_status(core::ErrorCode code) {
    switch (code) {
    case core::ErrorCode::llm_timeout:
        return core::LlmStatus::timeout;
    case core::ErrorCode::llm_rate_limited:
        return core::LlmStatus::rate_limited;
    case core::ErrorCode::llm_invalid_response:
        return core::LlmStatus::invalid_response;
    default:
        return core::LlmStatus::unavailable;
    }
}

/* The extraction's bound: one short generation on the reply client, after the reply is out. Ten seconds and one
   retry are the plan's numbers — the tail may hold the one lane, so it gets a fifth of the reply's own deadline and
   half its retries, and a server that is slow twice is not asked again. */
constexpr std::chrono::milliseconds kExtractionTimeout{10'000};
constexpr std::size_t kExtractionRetries = 1;

/* What the model is told to write. The schema itself is the adapter's and travels as `response_format`, so the text
   only says what a fact is; the bounds and the range check below are the same three facts, 64/512 characters and a
   0..1 confidence that docs/MEMORY.md § Facts states and the schema repeats. */
constexpr std::string_view kExtractionInstruction =
    "Ты извлекаешь устойчивые факты о собеседнике из его собственных сообщений. "
    "Верни строго валидный JSON по заданной схеме: поле facts со списком фактов, у каждого key, value и confidence. "
    "key — короткое английское имя в snake_case (например, favourite_drink); "
    "value — короткая фраза на русском, как сказал бы он сам; "
    "confidence — число от 0 до 1, насколько ты уверен в факте. "
    "Не больше трёх фактов: только то, что он сообщил о себе — предпочтения, планы, обещания. "
    "Если фактов нет, верни пустой список.";

constexpr std::size_t kMaxFacts = 3;
constexpr std::size_t kMaxFactKeyChars = 64;
constexpr std::size_t kMaxFactValueChars = 512;

/* One fact as the answer stated it, before the store keys it by chat. */
struct ExtractedFact {
    std::string key;
    std::string value;
    double confidence = 0.0;
};

/* Code points, as the schema's maxLength counts them: a 512-character Russian value is 1,024 bytes. Every string
   here came out of a nlohmann parse, so its UTF-8 is valid — a byte that does not continue a sequence starts one. */
std::size_t code_points(std::string_view text) {
    return static_cast<std::size_t>(
        std::ranges::count_if(text, [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }));
}

/* The answer as facts, or the one reason it is not one. The whole answer is accepted or refused as a unit: a reply
   with one bad fact is a reply the model got wrong, and counting it once is what the metric means. A server may
   ignore its schema, so every bound is checked here too — the object holds exactly `facts`, an array of at most
   three, each exactly key, value and confidence, the numbers short and the confidence in 0..1. */
std::expected<std::vector<ExtractedFact>, std::string_view> parse_facts(const std::string& text) {
    using nlohmann::json;
    const auto doc = json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object() || doc.size() != 1 || !doc.contains("facts")) {
        return std::unexpected(std::string_view{"the answer is not an object holding only facts"});
    }
    const auto& facts = doc.at("facts");
    if (!facts.is_array() || facts.size() > kMaxFacts) {
        return std::unexpected(std::string_view{"facts is not an array of at most 3"});
    }
    std::vector<ExtractedFact> parsed;
    parsed.reserve(facts.size());
    for (const auto& fact : facts) {
        if (!fact.is_object() || fact.size() != 3 || !fact.contains("key") || !fact.contains("value") ||
            !fact.contains("confidence")) {
            return std::unexpected(std::string_view{"a fact is not an object of exactly key, value and confidence"});
        }
        if (!fact.at("key").is_string() || !fact.at("value").is_string()) {
            return std::unexpected(std::string_view{"a fact's key or value is not a string"});
        }
        const auto key = fact.at("key").get<std::string>();
        const auto value = fact.at("value").get<std::string>();
        if (key.empty() || code_points(key) > kMaxFactKeyChars) {
            return std::unexpected(std::string_view{"a fact's key length is out of range"});
        }
        if (value.empty() || code_points(value) > kMaxFactValueChars) {
            return std::unexpected(std::string_view{"a fact's value length is out of range"});
        }
        const auto& confidence = fact.at("confidence");
        if (!confidence.is_number()) return std::unexpected(std::string_view{"a fact's confidence is not a number"});
        const auto score = confidence.get<double>();
        /* Not clamped and not skipped: an answer outside the range is the schema broken, so the answer goes. JSON
           has no NaN, so a parsed number is an ordinary one and the two comparisons are exhaustive. */
        if (score < 0.0 || score > 1.0) {
            return std::unexpected(std::string_view{"a fact's confidence is outside 0..1"});
        }
        parsed.push_back(ExtractedFact{key, value, score});
    }
    return parsed;
}

/* What both tails read: the burst in the order it was said, one message per line — the husband's own words, not the
   reply the model invented, and not a second read of the store. The burst's own bound (RULE-BRAIN-02/04) is what caps
   this: the runner holds at most 32 messages and hands a chat's batch over whole. */
std::string burst_text(const std::deque<core::channel::MessageReceivedEvent>& batch) {
    std::string text;
    for (const auto& evt : batch) {
        if (evt.message.text.empty()) continue;
        if (!text.empty()) text += '\n';
        text += evt.message.text;
    }
    return text;
}

/* The proposal's bound: three numbers need no more than this, and a mood is worth less than a second wait — so one
   attempt at ten seconds, where the extraction gets its single retry. */
constexpr std::chrono::milliseconds kMoodDeltaTimeout{10'000};
constexpr std::int32_t kMoodDeltaMaxTokens = 64;

/* What the model is told to write. The schema — three deltas in ±1 — travels as `response_format`; this text only says
   what a delta means, and the parse below refuses anything the schema would have refused. The model proposes, the
   engine decides: no label, no taxonomy, and nothing here can leave the state's bounds. */
constexpr std::string_view kMoodDeltaInstruction =
    "Ты оцениваешь, как разговор повлиял на настроение собеседницы. Верни строго валидный JSON по заданной схеме: "
    "поля valence_delta, arousal_delta и energy_delta — три числа от -1 до 1. "
    "valence_delta — насколько разговор стал теплее (+) или холоднее (-) по словам собеседника; "
    "arousal_delta — насколько он взбудоражен; energy_delta — сколько в нём энергии. "
    "Сдвиги небольшие, обычно десятые доли: если настроение не изменилось, верни нули.";

} // namespace

aw::tpl::threading::tasks::Task<void> LlmHandler::handle(core::channel::MessageReceivedEvent evt,
                                                         aw::tpl::threading::CancellationToken cancel) {
    std::deque<core::channel::MessageReceivedEvent> batch;
    batch.push_back(std::move(evt));
    co_await handle_batch(std::move(batch), cancel);
}

/* One burst, one answer. The typing indicator and the presence pause happen once, then the newest stored window and
   the burst are turned into the bounded prompt, and the model is asked once for the last message. The earlier
   messages of the burst are context: the husband who sends three messages gets one reply. */
aw::tpl::threading::tasks::Task<void> LlmHandler::handle_batch(std::deque<core::channel::MessageReceivedEvent> batch,
                                                               aw::tpl::threading::CancellationToken cancel) {
    if (batch.empty()) co_return;
    const auto trace = batch.back().trace_id;
    const auto chat_id = batch.back().message.chat_id;
    const auto message_id = batch.back().message.message_id;
    const auto started = now();
    tel::Trace("brain: llm start trace={} chat={} burst={}", trace, chat_id, batch.size());

    /* The typing indicator first, then the presence pause the echo already had: the reply reads as typed, not as a
       machine answering in 40 milliseconds. One of each per burst. */
    bus_->publish(core::channel::SendTypingCommand{trace, chat_id});
    const auto delay_ms = delay_policy_->pick();
    try {
        co_await sleep_(delay_ms, cancel);
    } catch (const aw::tpl::OperationCanceledException&) {
        tel::Debug("brain: llm cancelled during the presence pause trace={}", trace);
        co_return;
    }
    if (cancel.is_cancellation_requested()) co_return;

    /* Whether this burst feeds the fact store at all: the option, and the sender — only the husband's chat by
       default, because a contact's message is not his memory. The burst text is taken now, because the prompt below
       takes the messages by move, and both tails must read what he wrote rather than what the model answered. */
    const bool extract =
        facts_.enabled && (facts_.extract_contacts || batch.back().message.sender_user_id == husband_user_id_);
    const auto burst = burst_text(batch);

    /* After the pause, so a save the writer is still finishing for the previous turn has landed. A failed read is
       the store's own Error line and counter; the reply goes out with the system text and the burst alone. */
    auto history = co_await memory_->recent(trace, chat_id, PromptBudget::recent_message_limit);
    if (!history) {
        tel::Warn("brain: history unavailable trace={} chat={} code={} — answering without it", trace, chat_id,
                  history.error().code_name());
    }
    /* Recall: the query is embedded first, then the chat's newest embedded messages are ranked against it. Both are
       best-effort — a failure is one Warn and one counter and the reply simply goes out without older context. */
    std::vector<core::SearchHit> excerpts;
    std::string excerpt_model;
    if (history && !history->empty()) {
        auto query_text = recall_query_text(*history, batch);
        if (!query_text.empty()) {
            auto embedding =
                co_await llm_->embed(core::llm::EmbeddingRequest{.trace_id = trace, .input = std::move(query_text)});
            telemetry_->embedding_request(embedding ? core::EmbeddingStatus::ok
                                                    : core::embedding_status(embedding.error().code));
            if (embedding) {
                const auto search_started = now();
                auto hits = co_await memory_->similar_messages(trace, chat_id, embedding->model, embedding->vector,
                                                               core::kSearchHits);
                telemetry_->observe_memory_search(now() - search_started);
                if (hits) {
                    telemetry_->memory_search_hits(hits->size());
                    excerpts = std::move(*hits);
                    excerpt_model = embedding->model;
                } else {
                    tel::Warn("brain: recall search failed trace={} chat={} code={} — answering without it", trace,
                              chat_id, hits.error().code_name());
                }
            } else {
                tel::Warn("brain: recall embedding failed trace={} chat={} code={} — answering without it", trace,
                          chat_id, embedding.error().code_name());
            }
        }
    }
    if (cancel.is_cancellation_requested()) co_return;

    /* The facts the store knows about him, at or above the floor: the prompt's "what I know" section. Best-effort like
       recall — a failed read is one Warn and the reply goes out without them. */
    std::vector<core::UserFact> facts;
    auto recalled_facts = co_await memory_->facts_for(trace, chat_id, facts_.min_confidence, PromptBudget::facts_limit);
    if (recalled_facts) {
        facts = std::move(*recalled_facts);
    } else {
        tel::Warn("brain: facts unavailable trace={} chat={} code={} — answering without them", trace, chat_id,
                  recalled_facts.error().code_name());
    }

    /* The approved profile, read once per generation: an approval that lands after this handler was built is what the
       next reply speaks in. A profile this read cannot answer — none approved, a failed read, a row this build cannot
       parse — is the engine's Warn and leaves `llm.system_prompt` with no examples, so the prompt reads as it did
       before a profile existed. */
    co_await personality_->refresh(trace);
    /* The chat's state, read once per generation and before the prompt: its label decides which approved examples fill
       the style section, so a sad turn is anchored by the words she wrote sad. The engine's read never fails — a
       missing or unusable row is the neutral baseline — so the reply is never held up by a mood. */
    const auto mood_state = co_await mood_->state(trace, chat_id);

    PromptRequest prompt_request;
    /* The persona source is asked per generation, never captured at construction: a reload that swapped
       `llm.system_prompt` is what this reply is built on. The approved profile wins over it, as it always has. */
    const auto base_prompt = prompt_source_->current();
    prompt_request.system_prompt = std::string{personality_->system_prompt(base_prompt)};
    prompt_request.style_examples = personality_->style_examples(mood_state.label());
    /* The same read colours the tone: the builder adds the mood's one-line guidance when the state is off the baseline
       and drops it whole when the prompt has no room. `state` answers the baseline rather than failing, so a mood the
       store could not read is one Warn inside the engine and a prompt without the section — never a failed reply. */
    prompt_request.mood = mood_state.label();
    if (history) prompt_request.history = std::move(*history);
    prompt_request.excerpts = std::move(excerpts);
    prompt_request.excerpt_model = std::move(excerpt_model);
    prompt_request.facts = std::move(facts);
    for (auto& evt : batch)
        prompt_request.current.push_back(std::move(evt.message));
    auto prompt = prompt_->build(prompt_request);
    tel::Debug("brain: prompt trace={} messages={} selected={} tokens={} recent_cut={} current_cut={} system_cut={}",
               trace, prompt.messages.size(), prompt.record.selected_message_ids.size(), prompt.record.estimated_tokens,
               prompt.record.recent_truncated, prompt.record.current_truncated, prompt.record.system_truncated);
    if (!prompt.record.excerpt_message_ids.empty() || prompt.record.excerpts_truncated) {
        tel::Debug("brain: recall trace={} selected={} model='{}' scores=[{}] cut={}", trace,
                   prompt.record.excerpt_message_ids.size(), prompt.record.excerpt_model,
                   fmt::join(prompt.record.excerpt_scores, ", "), prompt.record.excerpts_truncated);
    }
    /* Counted after the cuts: the metric is what the model was actually told, not what the store offered. The record
       stays a number — the store's own Debug line is what names a key. */
    if (prompt.record.facts_included > 0 || prompt.record.facts_truncated) {
        tel::Debug("brain: facts in prompt trace={} used={} cut={}", trace, prompt.record.facts_included,
                   prompt.record.facts_truncated);
    }
    telemetry_->facts_used(prompt.record.facts_included);
    if (prompt.record.style_examples_included > 0 || prompt.record.style_examples_truncated) {
        tel::Debug("brain: personality in prompt trace={} used={} cut={}", trace, prompt.record.style_examples_included,
                   prompt.record.style_examples_truncated);
    }
    /* Always logged: the label is the one fact about the tone a reader needs, and the cut says whether the model was
       told it. */
    tel::Debug("brain: mood in prompt trace={} label={} cut={}", trace, core::mood_label_name(mood_state.label()),
               prompt.record.mood_truncated);

    core::llm::GenerateRequest request;
    request.trace_id = trace;
    request.messages = std::move(prompt.messages);
    const auto generation_started = now();
    auto result = co_await llm_->generate(std::move(request), cancel);
    /* Reported before the shutdown check: the completion happened even when its reply must not be published. */
    telemetry_->observe_llm_generation(now() - generation_started);
    telemetry_->llm_request(result ? core::LlmStatus::ok : llm_status(result.error().code));

    core::channel::SendMessageCommand cmd;
    cmd.trace_id = trace;
    cmd.message.chat_id = chat_id;
    cmd.message.reply_to_message_id = message_id;
    if (result) {
        cmd.message.text = std::move(result->reply);
        tel::Info("brain: llm reply trace={} chat={} reply_len={} prompt_tokens={} completion_tokens={} actions={}",
                  trace, chat_id, cmd.message.text.size(), result->prompt_tokens, result->completion_tokens,
                  result->actions.size());
    } else {
        const auto& error = result.error();
        tel::Error("brain: llm failed trace={} chat={} code={}: {}", trace, chat_id, error.code_name(), error.message);
        cmd.message.text = std::string{kFallbackReply};
    }
    /* The generation may have returned just as stop() cancelled; never publish once shutdown began. The check and
       the publish are not atomic — a stop that lands between them still puts one command on the bus — which is the
       contract, not a gap a lock here could close: the composition root drains once more after stop() returned, so
       that command reaches a consumer that is still alive. */
    if (cancel.is_cancellation_requested()) co_return;
    /* The rendered reply, not the model's: this is the text Telegram echoes in MessageSentEvent, so the conversation
       history stores what was actually said — the fallback included, which is one more thing a person would have
       typed. */
    cmd.message.text = style_.render(cmd.message.text);
    bus_->publish(cmd);
    telemetry_->observe_processing(now() - started);
    /* The two tails, in this order: after the reply, on the same client and the same lane. A fact comes from what the
       husband wrote — never from what the model invented in the reply — and the reply is not made to wait for either.
       The mood proposal reads the same burst, so it judges his words too rather than grading the model's own answer.
       A failed generation skips both: the server that just spent its retries and its deadline is not asked again. */
    if (result) {
        if (extract) co_await extract_facts(trace, chat_id, message_id, burst, cancel);
        co_await update_mood(trace, chat_id, burst, cancel);
    }
    co_return;
}

/* One strict answer over the burst, then one store write per accepted fact. Everything that can go wrong here is
   observable and nothing here touches the reply: a failed call is one Warn and `facts_rejected_total`, an answer the
   schema refuses is one Warn with the reason and the same counter, and a fact the store refuses is the store's own
   Error line (its `fact_confidence_invalid` included) plus one Warn naming the key. Nothing is retried beyond the
   request's own single retry. */
aw::tpl::threading::tasks::Task<void> LlmHandler::extract_facts(core::TraceId trace, core::ChatId chat_id,
                                                                core::MessageId message_id, std::string_view burst,
                                                                aw::tpl::threading::CancellationToken cancel) {
    core::llm::GenerateRequest request;
    request.trace_id = trace;
    request.response_schema = core::llm::ResponseSchema::facts;
    request.bound = core::llm::GenerateBound{kExtractionTimeout, kExtractionRetries};
    request.messages.push_back({.role = "system", .content = std::string{kExtractionInstruction}});
    request.messages.push_back({.role = "user", .content = std::string{burst}});
    auto answer = co_await llm_->generate(std::move(request), cancel);
    if (!answer) {
        tel::Warn("brain: fact extraction failed trace={} chat={} code={}", trace, chat_id, answer.error().code_name());
        telemetry_->facts_rejected();
        co_return;
    }
    auto facts = parse_facts(answer->text);
    if (!facts) {
        tel::Warn("brain: facts rejected trace={} chat={} reason={}", trace, chat_id, facts.error());
        telemetry_->facts_rejected();
        co_return;
    }
    for (const auto& extracted : *facts) {
        core::UserFact fact;
        fact.chat_id = chat_id;
        fact.key = extracted.key;
        fact.value = extracted.value;
        fact.confidence = extracted.confidence;
        fact.source_message_id = message_id;
        auto written = co_await memory_->upsert_fact(trace, std::move(fact));
        if (!written) {
            /* The key stays out of this line: it is the fact's Debug line that names it, never a Warn about a
               refusal a log reader would grep by code. */
            tel::Warn("brain: fact not stored trace={} chat={} code={}", trace, chat_id, written.error().code_name());
            continue;
        }
        /* The key is logged, the value never: a fact is the husband's own words about his life. */
        tel::Debug("brain: fact stored trace={} chat={} key='{}'", trace, chat_id, extracted.key);
        telemetry_->facts_written();
    }
    co_return;
}

/* One bounded proposal over the burst, its answer parsed and clamped by the engine, one update per reply. Everything
   that can go wrong here is one Warn and one `mood_updates_total{label=error}`: a failed call, an answer the schema
   refuses, and a stop that cancelled the call. Nothing here touches the reply or the store — the engine owns the row,
   and a failed write is the engine's own Warn, counted by nobody as a mood update. */
aw::tpl::threading::tasks::Task<void> LlmHandler::update_mood(core::TraceId trace, core::ChatId chat_id,
                                                              std::string_view burst,
                                                              aw::tpl::threading::CancellationToken cancel) {
    core::llm::GenerateRequest request;
    request.trace_id = trace;
    request.response_schema = core::llm::ResponseSchema::mood;
    request.bound = core::llm::GenerateBound{kMoodDeltaTimeout, 0, kMoodDeltaMaxTokens};
    request.messages.push_back({.role = "system", .content = std::string{kMoodDeltaInstruction}});
    request.messages.push_back({.role = "user", .content = std::string{burst}});
    try {
        auto answer = co_await llm_->generate(std::move(request), cancel);
        if (!answer) {
            tel::Warn("brain: mood proposal failed trace={} chat={} code={} — the reply is already out", trace, chat_id,
                      answer.error().code_name());
            telemetry_->mood_update(core::MoodLabel::error);
            co_return;
        }
        auto delta = parse_mood_delta(answer->text);
        if (!delta) {
            tel::Warn("brain: mood proposal rejected trace={} chat={} reason={} — the state is unchanged", trace,
                      chat_id, delta.error());
            telemetry_->mood_update(core::MoodLabel::error);
            co_return;
        }
        auto updated = co_await mood_->update(trace, chat_id, *delta);
        if (!updated) {
            /* The engine logged the failure; it counted no update, because no state moved. */
            tel::Warn("brain: mood proposal not stored trace={} chat={} code={}", trace, chat_id,
                      updated.error().code_name());
            co_return;
        }
        tel::Debug("brain: mood proposal applied trace={} chat={} label={}", trace, chat_id,
                   core::mood_label_name(updated->label()));
    } catch (const aw::tpl::OperationCanceledException&) {
        /* The last tail there is: a stop that lands here has nothing left to cancel, so the handler completes
           normally instead of asking the runner to catch an exception a side feature threw. */
        tel::Warn("brain: mood proposal cancelled trace={} chat={} — the reply is already out, the state is unchanged",
                  trace, chat_id);
        telemetry_->mood_update(core::MoodLabel::error);
    }
    co_return;
}

} // namespace aw::smlq_sfw::brain
