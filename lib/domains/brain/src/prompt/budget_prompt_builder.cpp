/** @file budget_prompt_builder.cpp The budget arithmetic: fixed sections capped, the window cut oldest-first by
    whole messages, the semantic excerpts, the known facts, the approved style examples and the mood guidance behind
    it, and the turn's own text as the tail — the message being answered, the words of a note or the description of an
    image behind its provenance, or the instruction of a turn that answers nothing */

#include "budget_prompt_builder.hpp"

#include "brain/personality.hpp"
#include "prompt/token_budget.hpp"

#include <fmt/chrono.h>
#include <fmt/format.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::brain {

namespace {

/* One context turn, in chronological order. */
struct Candidate {
    core::MessageId message_id;
    const char* role;
    std::string text;
};

/* The section's header. Its tokens are paid before any excerpt; a budget smaller than it would show a header over
   nothing, so the section is dropped instead. */
constexpr std::string_view kExcerptHeader = "Ранее в этом разговоре:";

/* What the bot knows about him, beside it: the same rule — the header is paid first and a section that cannot hold
   one line is dropped whole. */
constexpr std::string_view kFactsHeader = "Что я знаю о собеседнике:";

/* The approved style examples, after the facts: the header's tokens are paid first, as for every section. */
constexpr std::string_view kPersonalityHeader = "Так я пишу:";

/* Mood's section, priority 7: the label and exactly three fixed style lines. The strings are code — a configurable
   instruction set is not this phase's — and test_prompt_mood.cpp pins them. The header says what the section may not
   do, because a section about tone must never be read as a licence to change the answer. */
struct MoodGuidance {
    std::string_view label;
    std::array<std::string_view, 3> instructions;
};

constexpr MoodGuidance kSadGuidance{"грустное",
                                    {"Говори тише, мягче и короче.", "Не восклицай и не подбадривай через силу.",
                                     "Будь рядом, а не старайся развеселить."}};

constexpr MoodGuidance kHappyGuidance{
    "весёлое",
    {"Говори теплее и живее.", "Позволь себе больше эмоций и восклицаний.", "Фразы короче и легче, ритм бодрее."}};

/* The label's guidance, or nothing: a neutral label is the baseline, which the approved profile already sounds like, so
   it adds no section. `error` is a metric status no chat is ever in and takes the same path. */
[[nodiscard]] std::optional<std::string> mood_guidance(core::MoodLabel label) {
    const MoodGuidance* guidance = nullptr;
    if (label == core::MoodLabel::sad) guidance = &kSadGuidance;
    if (label == core::MoodLabel::happy) guidance = &kHappyGuidance;
    if (guidance == nullptr) return std::nullopt;
    auto text =
        fmt::format("Настроение: {}. Это только стиль — смысл, факты и просьбы собеседника важнее.\n", guidance->label);
    for (const auto& instruction : guidance->instructions)
        text += fmt::format("- {}\n", instruction);
    return text;
}

const char* role_of(core::MessageDirection direction) {
    return direction == core::MessageDirection::outgoing ? "assistant" : "user";
}

/* How a stored turn says how it arrived: a transcript or a description is prefixed, a typed message is not, so its
   line stays exactly what every earlier phase built. A prefix, not a tag with a closing half — there is no markup
   protocol here, so nothing in the text can end the prefix early. The current message's field is the turn's own
   business and is rendered below, behind the same word. */
std::string_view provenance(core::MessageKind kind) {
    switch (kind) {
    case core::MessageKind::voice:
        return "[voice note] ";
    case core::MessageKind::image:
        return "[photo] ";
    case core::MessageKind::sticker:
        return "[sticker] ";
    case core::MessageKind::video_note:
        return "[video note] ";
    case core::MessageKind::text:
        break;
    }
    return {};
}

/* The typed field a spoken turn arrives as: `[voice note 42 s] ` in front of the transcript. A stored row keeps no
   duration, so its prefix cannot carry one — that is the one difference from `provenance`, and the length is left out
   when the channel reports none rather than shown as `0 s`. */
std::string spoken_prefix(std::int32_t duration_seconds) {
    if (duration_seconds > 0) return fmt::format("[voice note {} s] ", duration_seconds);
    return "[voice note] ";
}

/* The turn's own message when it is the one the transcript or the description belongs to, and nothing otherwise: the
   field is rendered for the kind that produces it only, so a request cannot paint a typed message as something he said
   or sent. */
const core::channel::Attachment* attached(const core::channel::IncomingMessage& message) {
    if (!message.attachment) return nullptr;
    return &message.attachment.value();
}

} // namespace

PromptResult BudgetPromptBuilder::build(const PromptRequest& request) const {
    PromptResult result;

    const auto system_text = detail::truncate_head(request.system_prompt, PromptBudget::system_tokens);
    result.record.system_truncated = detail::estimate_tokens(request.system_prompt) > PromptBudget::system_tokens;
    result.messages.push_back(
        core::llm::ChatMessage{.role = "system", .content = system_text, .tool_calls = {}, .tool_call_id = {}});
    result.record.estimated_tokens += detail::estimate_tokens(system_text);

    /* A turn with nothing to answer — a proactive one — is told what to do instead: its instruction stands where a
       reply's burst stands, out of the task-instruction slot, and it is the prompt's last message. A request with
       neither is the misuse the guard refuses, before anything reads past the end of an empty burst. */
    const bool instruction_turn = request.current.empty();
    if (instruction_turn && request.instruction.empty()) return result;

    /* The turn's own text, and the cap it is paid from: a reply's last message out of the current-message slot, an
       instruction out of the task-instruction one. Both keep their tail, which is the ask. A spoken or a seen turn's own
       field is its text behind the media's provenance line, paid from the same slot: the prefix is paid first and the
       text gets what is left, so a cut transcript still says it was spoken and a cut description still says it was seen.
       The cut lands in `current_truncated` like any other turn's, and it is the only record: which field it belonged to
       is not a second fact. */
    const std::size_t own_cap =
        instruction_turn ? PromptBudget::task_instructions_tokens : PromptBudget::current_message_tokens;
    std::string own = instruction_turn ? request.instruction : request.current.back().text;
    bool own_cut = detail::estimate_tokens(own) > own_cap;
    if (!instruction_turn) {
        if (const auto* attachment = attached(request.current.back())) {
            /* The prefix is empty unless the message's own attachment is of the field's kind — the attachment is the one
            authority on how it arrived — so a description set on a voice note is ignored rather than painted on. An
            image's line is the very word `provenance` gives its stored row: one table, so the prompt reads alike whether
            the description arrives now or from the store months later. Both branches are strings, so the view
            `provenance` answers cannot dangle beside `spoken_prefix`'s temporary. */
            const bool spoken = attachment->kind == core::channel::MediaKind::voice && request.transcript.has_value();
            const std::string prefix = spoken ? spoken_prefix(attachment->duration_seconds)
                                              : std::string{provenance(seen_message_kind(attachment->kind))};
            const std::string* field = nullptr;
            if (spoken)
                field = &*request.transcript;
            else if (request.description && !prefix.empty())
                field = &*request.description;
            if (field != nullptr) {
                const std::size_t prefix_tokens = detail::estimate_tokens(prefix);
                const std::size_t room = own_cap > prefix_tokens ? own_cap - prefix_tokens : 0;
                own = fmt::format("{}{}", prefix, detail::truncate_tail(*field, room));
                own_cut = detail::estimate_tokens(*field) > room;
            }
        }
    }
    const auto own_text = detail::truncate_tail(own, own_cap);
    result.record.current_truncated = own_cut;

    const auto is_current = [&](core::MessageId id) {
        return std::ranges::any_of(request.current, [id](const auto& message) { return message.message_id == id; });
    };

    /* Oldest first: the stored window without the burst (the writer may already have stored those messages), then
       the burst's earlier messages. The last message is the one being answered and is added separately. */
    std::vector<Candidate> candidates;
    for (const auto& message : std::views::reverse(request.history)) {
        if (is_current(message.message_id)) continue;
        candidates.push_back(
            Candidate{.message_id = message.message_id,
                      .role = message.direction == core::MessageDirection::outgoing ? "assistant" : "user",
                      .text = fmt::format("{}{}", provenance(message.kind), message.text)});
    }
    for (std::size_t index = 0; index + 1 < request.current.size(); ++index) {
        candidates.push_back(Candidate{.message_id = request.current.at(index).message_id,
                                       .role = "user",
                                       .text = request.current.at(index).text});
    }

    /* The newest suffix that fits, whole messages only: a section with no room is dropped whole, never cut. The
       section cap is this phase's, and can never exceed what the fixed sections leave. */
    const std::size_t budget = std::min(PromptBudget::recent_context_tokens, PromptBudget::optional_tokens);
    std::size_t start = candidates.size();
    std::size_t used = 0;
    while (start > 0) {
        const std::size_t tokens = detail::estimate_tokens(candidates.at(start - 1).text);
        if (used + tokens > budget) break;
        used += tokens;
        --start;
    }
    result.record.recent_truncated = start > 0;

    /* Recall's section, priority 3: the store ranked the hits by similarity, the prompt shows them chronologically so
       the model reads a conversation and not a list. A hit already in the window or the burst is not repeated; whole
       excerpts only, the newest kept and the oldest dropped, the same rule the window follows. */
    std::vector<core::SearchHit> excerpts;
    for (const auto& hit : request.excerpts) {
        if (is_current(hit.message.message_id)) continue;
        const auto in_window = std::ranges::any_of(
            candidates.begin() + static_cast<std::ptrdiff_t>(start), candidates.end(),
            [&](const Candidate& candidate) { return candidate.message_id == hit.message.message_id; });
        if (!in_window) excerpts.push_back(hit);
    }
    std::ranges::sort(excerpts, [](const core::SearchHit& left, const core::SearchHit& right) {
        if (left.message.created_at != right.message.created_at)
            return left.message.created_at < right.message.created_at;
        return left.message.message_id < right.message.message_id;
    });
    const std::size_t remaining = PromptBudget::optional_tokens > used ? PromptBudget::optional_tokens - used : 0;
    const std::size_t excerpt_budget = std::min(PromptBudget::memory_excerpts_tokens, remaining);
    std::size_t excerpt_start = excerpts.size();
    std::size_t excerpt_used = detail::estimate_tokens(kExcerptHeader);
    while (excerpt_start > 0) {
        const std::size_t tokens = detail::estimate_tokens(excerpts.at(excerpt_start - 1).message.text);
        if (excerpt_used + tokens > excerpt_budget) break;
        excerpt_used += tokens;
        --excerpt_start;
    }
    result.record.excerpts_truncated = excerpt_start > 0;
    if (excerpt_start < excerpts.size()) {
        std::string section{kExcerptHeader};
        section += '\n';
        for (std::size_t index = excerpt_start; index < excerpts.size(); ++index) {
            const auto& hit = excerpts.at(index);
            section += fmt::format("- [{:%Y-%m-%d}] {}: {}{}\n", hit.message.created_at, role_of(hit.message.direction),
                                   provenance(hit.message.kind), hit.message.text);
            result.record.excerpt_message_ids.push_back(hit.message.message_id);
            result.record.excerpt_scores.push_back(hit.score);
        }
        result.record.excerpt_model = request.excerpt_model;
        result.messages.push_back(core::llm::ChatMessage{
            .role = "system", .content = std::move(section), .tool_calls = {}, .tool_call_id = {}});
        result.record.estimated_tokens += excerpt_used;
    }

    /* Facts, priority 4: what the store knows about him, one `key: value` line each, in the store's own order (newest
       updated first). The section takes what Recall's left and a line that does not fit ends it whole — a fact is
       never cut, and the rest are recorded as dropped. */
    const std::size_t spent = excerpt_start < excerpts.size() ? used + excerpt_used : used;
    const std::size_t facts_room = PromptBudget::optional_tokens > spent ? PromptBudget::optional_tokens - spent : 0;
    const std::size_t facts_budget = std::min(PromptBudget::facts_tokens, facts_room);
    std::size_t facts_used = detail::estimate_tokens(kFactsHeader);
    std::size_t facts_included = 0;
    std::string facts_section;
    if (facts_budget >= facts_used) {
        for (const auto& fact : request.facts) {
            const auto line = fmt::format("- {}: {}\n", fact.key, fact.value);
            const std::size_t tokens = detail::estimate_tokens(line);
            if (facts_used + tokens > facts_budget) break;
            facts_used += tokens;
            facts_section += line;
            ++facts_included;
        }
    }
    result.record.facts_included = facts_included;
    result.record.facts_truncated = facts_included < request.facts.size();
    if (facts_included > 0) {
        std::string section{kFactsHeader};
        section += '\n';
        section += facts_section;
        result.messages.push_back(core::llm::ChatMessage{
            .role = "system", .content = std::move(section), .tool_calls = {}, .tool_call_id = {}});
        result.record.estimated_tokens += facts_used;
    }

    /* Personality's section, priority 6: the approved examples, at most five and one whole line each. The persona is
       already the first system message — the handler hands the loaded profile's text in as `system_prompt` — so this
       section adds style only, after the facts and before the window's turns. A section that cannot hold one example
       is dropped whole rather than shown as a header over nothing. */
    const std::size_t facts_spent = facts_included > 0 ? facts_used : 0;
    const std::size_t personality_room =
        PromptBudget::optional_tokens > spent + facts_spent ? PromptBudget::optional_tokens - spent - facts_spent : 0;
    const std::size_t personality_budget = std::min(PromptBudget::personality_tokens, personality_room);
    const std::size_t examples_offered = std::min(request.style_examples.size(), kMaxStyleExamples);
    std::size_t personality_used = detail::estimate_tokens(kPersonalityHeader);
    std::size_t examples_included = 0;
    std::string personality_lines;
    if (personality_budget >= personality_used) {
        for (std::size_t index = 0; index < examples_offered; ++index) {
            const auto line = fmt::format("- {}\n", request.style_examples.at(index).text);
            const std::size_t tokens = detail::estimate_tokens(line);
            if (personality_used + tokens > personality_budget) break;
            personality_used += tokens;
            personality_lines += line;
            ++examples_included;
        }
    }
    result.record.style_examples_included = examples_included;
    result.record.style_examples_truncated = examples_included < request.style_examples.size();
    if (examples_included > 0) {
        std::string section{kPersonalityHeader};
        section += '\n';
        section += personality_lines;
        result.messages.push_back(core::llm::ChatMessage{
            .role = "system", .content = std::move(section), .tool_calls = {}, .tool_call_id = {}});
        result.record.estimated_tokens += personality_used;
    }

    /* Mood's section, priority 7 and last of the optional ones: the label and three fixed lines, included whole or
       dropped whole. Its only inputs are the label and those strings, so it can carry no fact, excerpt or tool result —
       the tone moves and the content does not. A section that does not fit is not shown at all: `mood_truncated` is the
       record of that. */
    const std::size_t personality_spent = examples_included > 0 ? personality_used : 0;
    const std::size_t before_mood = spent + facts_spent + personality_spent;
    const std::size_t mood_room =
        PromptBudget::optional_tokens > before_mood ? PromptBudget::optional_tokens - before_mood : 0;
    const std::size_t mood_budget = std::min(PromptBudget::mood_tokens, mood_room);
    if (auto section = mood_guidance(request.mood)) {
        const std::size_t mood_used = detail::estimate_tokens(*section);
        if (mood_used <= mood_budget) {
            result.messages.push_back(core::llm::ChatMessage{
                .role = "system", .content = std::move(*section), .tool_calls = {}, .tool_call_id = {}});
            result.record.estimated_tokens += mood_used;
        } else {
            result.record.mood_truncated = true;
        }
    }

    for (std::size_t index = start; index < candidates.size(); ++index) {
        const auto& candidate = candidates.at(index);
        result.messages.push_back(core::llm::ChatMessage{
            .role = candidate.role, .content = candidate.text, .tool_calls = {}, .tool_call_id = {}});
        result.record.selected_message_ids.push_back(candidate.message_id);
    }
    /* Last, as the turn: the message being answered or the instruction that starts the turn. The instruction has no id
       — it is not a stored message — so it is the one tail `selected_message_ids` does not name. */
    result.messages.push_back(
        core::llm::ChatMessage{.role = "user", .content = own_text, .tool_calls = {}, .tool_call_id = {}});
    if (!instruction_turn) result.record.selected_message_ids.push_back(request.current.back().message_id);

    result.record.estimated_tokens += used + detail::estimate_tokens(own_text);
    return result;
}

} // namespace aw::smlq_sfw::brain
