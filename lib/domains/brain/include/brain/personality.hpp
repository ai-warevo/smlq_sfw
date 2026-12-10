/** @file personality.hpp IPersonalityEngine, the approved-profile reader, kMaxStyleExamples, kMaxStoredStyleExamples and
    redact_personality_text — the persona a reply is built on */

#ifndef BRAIN_PERSONALITY_HPP
#define BRAIN_PERSONALITY_HPP

/* Personality is a versioned data record, not a self-modifying prompt: an operator's approval command appends a
   version (core::IMemoryStore::save_personality_profile) and Brain only ever reads the newest one. The engine owns
   the read, the fallback and the redaction, so a store with no profile, a failed read or a row edited outside the
   command all end the same way: the caller's `llm.system_prompt`, no examples, and one Warn. */

#include "core/storage/memory_store.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::brain {

/* At most this many approved examples reach one prompt: the style section takes no more than this many, however large
   the bank is. Pinned by test_personality.cpp and docs/MEMORY.md. */
inline constexpr std::size_t kMaxStyleExamples = 5;

/* At most this many examples a profile may be approved with. Larger than the section's cap because the bank has to
   cover three moods with enough examples left over for an untagged voice anchor. Pinned by test_approve_personality.cpp
   and docs/MEMORY.md. */
inline constexpr std::size_t kMaxStoredStyleExamples = 30;

/* What one redaction pass removed: the text with every match replaced by `[redacted]`, and how many matches went. A
   second pass over the result changes nothing, which is what lets the same redactor run again before the prompt. */
struct RedactionResult {
    std::string text;
    std::size_t removed = 0;
};

/* Removes phone numbers, e-mail addresses, tokens (a run of 32+ URL-safe characters) and URLs carrying credentials,
   and leaves `[redacted]` where each one was. A `[redacted]` marker already in the text is kept, never counted, so
   the pass is idempotent. Pure: no clock, no telemetry, no I/O, and it never logs the text it saw. */
[[nodiscard]] RedactionResult redact_personality_text(std::string_view text);

/* Redacts a whole profile — the persona text and every example — and answers how many matches went. The approval
   command runs it before anything reaches the table and the engine runs it again before the prompt, so both sweeps
   are this one function. */
std::size_t redact_profile(core::PersonalityProfile& profile);

/* The approved profile a reply is built on. `refresh` reads the store; the three accessors answer the version it
   loaded, version 0 being the fallback persona with no examples. The engine is refreshed and read from one lane —
   the reply's — so the accessors can alias the loaded profile. It has no write path: only the approval command
   appends a version, and an in-process edit of the profile is impossible by construction. */
class IPersonalityEngine {
public:
    virtual ~IPersonalityEngine() = default;

    /* Reads the newest approved profile and makes it current. A store with no profile, or a read that fails, is not
       a failure of the reply: the fallback persona is put back in place, a Warn names
       `personality_data_unavailable` and the reply goes out on `llm.system_prompt` with no examples. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<void> refresh(core::TraceId trace_id) = 0;

    /* The loaded profile: the version, its persona text and the examples approved with it. */
    [[nodiscard]] virtual const core::PersonalityProfile& profile() const = 0;

    /* The persona text of the loaded version, or `base` while none was approved — `base` is the caller's
       `IPromptSource::current()`, read per generation, so a reloaded `llm.system_prompt` is what the reply falls back
       on. Version 0 is the documented "no profile" marker, so this is the whole rule. */
    [[nodiscard]] virtual std::string_view system_prompt(std::string_view base) const = 0;

    /* The approved examples of the loaded version, ordered for one mood: the ones tagged with that label first, then
       the untagged ones (the voice anchor that holds for every mood), then the rest, and never more than
       kMaxStyleExamples. A tag this build does not know is used last, never dropped, and a version that was approved
       before examples carried tags is all "untagged", so nothing about an older profile changes. No I/O: the sort runs
       over the profile loaded by the last `refresh`. */
    [[nodiscard]] virtual std::vector<core::StyleExample> style_examples(core::MoodLabel label) const = 0;
};

/* The engine over the store. It holds no persona of its own: until a version is approved, the persona is the
   caller's `llm.system_prompt`, handed in on every read. */
[[nodiscard]] std::unique_ptr<IPersonalityEngine>
create_personality_engine(std::shared_ptr<core::IMemoryStore> store, std::shared_ptr<core::ITelemetry> telemetry);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_PERSONALITY_HPP
