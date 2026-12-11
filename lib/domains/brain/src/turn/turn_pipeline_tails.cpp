/** @file turn_pipeline_tails.cpp The reply's two bounded side calls after the published reply: the fact extraction,
    with its schema's own checks and one write per accepted fact, and the mood proposal the engine clamps */

#include "brain/turn_pipeline.hpp"

#include "brain/mood.hpp"

#include "telemetry/logger.hpp"

#include <aw/tpl/operation_canceled_exception.hpp>

#include <nlohmann/json.hpp>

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

/* One strict answer over the burst, then one store write per accepted fact. Everything that can go wrong here is
   observable and nothing here touches the reply: a failed call is one Warn and `facts_rejected_total`, an answer the
   schema refuses is one Warn with the reason and the same counter, and a fact the store refuses is the store's own
   Error line (its `fact_confidence_invalid` included) plus one Warn naming the key. Nothing is retried beyond the
   request's own single retry. */
aw::tpl::threading::tasks::Task<void> TurnPipeline::extract_facts(core::TraceId trace, core::ChatId chat_id,
                                                                  core::MessageId message_id, std::string_view burst,
                                                                  aw::tpl::threading::CancellationToken cancel) {
    core::llm::GenerateRequest request;
    request.trace_id = trace;
    request.response_schema = core::llm::ResponseSchema::facts;
    request.bound = core::llm::GenerateBound{kExtractionTimeout, kExtractionRetries};
    request.messages.push_back(
        {.role = "system", .content = std::string{kExtractionInstruction}, .tool_calls = {}, .tool_call_id = {}});
    request.messages.push_back({.role = "user", .content = std::string{burst}, .tool_calls = {}, .tool_call_id = {}});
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
aw::tpl::threading::tasks::Task<void> TurnPipeline::update_mood(core::TraceId trace, core::ChatId chat_id,
                                                                std::string_view burst,
                                                                aw::tpl::threading::CancellationToken cancel) {
    core::llm::GenerateRequest request;
    request.trace_id = trace;
    request.response_schema = core::llm::ResponseSchema::mood;
    request.bound = core::llm::GenerateBound{kMoodDeltaTimeout, 0, kMoodDeltaMaxTokens};
    request.messages.push_back(
        {.role = "system", .content = std::string{kMoodDeltaInstruction}, .tool_calls = {}, .tool_call_id = {}});
    request.messages.push_back({.role = "user", .content = std::string{burst}, .tool_calls = {}, .tool_call_id = {}});
    try {
        auto answer = co_await llm_->generate(std::move(request), cancel);
        if (!answer) {
            tel::Warn("brain: mood proposal failed trace={} chat={} code={} — the reply is already out", trace, chat_id,
                      answer.error().code_name());
            telemetry_->mood_update(core::MoodLabel::error);
            telemetry_->mood_proposal(core::MoodProposal::unanswered);
            co_return;
        }
        auto delta = parse_mood_delta(answer->text);
        if (!delta) {
            tel::Warn("brain: mood proposal rejected trace={} chat={} reason={} — the state is unchanged", trace,
                      chat_id, delta.error());
            telemetry_->mood_update(core::MoodLabel::error);
            telemetry_->mood_proposal(core::MoodProposal::invalid);
            co_return;
        }
        auto updated = co_await mood_->update(trace, chat_id, *delta);
        if (!updated) {
            /* The engine logged the failure; it counted no update, because no state moved. */
            tel::Warn("brain: mood proposal not stored trace={} chat={} code={}", trace, chat_id,
                      updated.error().code_name());
            telemetry_->mood_proposal(core::MoodProposal::unstored);
            co_return;
        }
        telemetry_->mood_proposal(core::MoodProposal::applied);
        tel::Debug("brain: mood proposal applied trace={} chat={} label={}", trace, chat_id,
                   core::mood_label_name(updated->label()));
    } catch (const aw::tpl::OperationCanceledException&) {
        /* The last tail there is: a stop that lands here has nothing left to cancel, so the handler completes
           normally instead of asking the runner to catch an exception a side feature threw. */
        tel::Warn("brain: mood proposal cancelled trace={} chat={} — the reply is already out, the state is unchanged",
                  trace, chat_id);
        telemetry_->mood_update(core::MoodLabel::error);
        telemetry_->mood_proposal(core::MoodProposal::cancelled);
    }
    co_return;
}

} // namespace aw::smlq_sfw::brain
