/** @file personality_engine.cpp PersonalityEngine: the newest approved profile over the store, the fallback persona
    and the redaction every load runs before the prompt */

#include "brain/personality.hpp"

#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::brain {

namespace {

constexpr std::string_view kFallbackNote = "the reply uses llm.system_prompt";

/* How far an example's tag is from the label being written: the label's own examples first, then the untagged ones,
   then everything else — a tag this build does not know is used last, never dropped. An empty tag is the "any mood"
   the approval command writes when the operator gives an example as a bare string. */
std::uint8_t mood_rank(const std::string& tag, std::string_view wanted) {
    if (tag.empty()) return 1;
    return tag == wanted ? 0 : 2;
}

/* The engine over the store. Version 0 — the loaded profile until a refresh reads a real one — is "no profile" and
   carries no text of its own: the caller's `llm.system_prompt` is what that version answers with. */
class PersonalityEngine final : public IPersonalityEngine {
public:
    PersonalityEngine(std::shared_ptr<core::IMemoryStore> store, std::shared_ptr<core::ITelemetry> telemetry)
        : store_(std::move(store)),
          telemetry_(std::move(telemetry)) {}

    [[nodiscard]] aw::tpl::threading::tasks::Task<void> refresh(core::TraceId trace_id) override {
        auto loaded = co_await store_->current_personality(trace_id);
        /* Both ways a store answers "there is no profile": a read this build could not complete, and a database
           with no approved version yet. Neither is a failed reply — the configured persona takes over. */
        if (!loaded) {
            warn("the profile could not be read", trace_id);
            telemetry_->personality_profile_load(0);
            telemetry_->set_personality_profile(0, 0, {});
            co_return;
        }
        if (!*loaded) {
            warn("no profile is approved yet", trace_id);
            telemetry_->personality_profile_load(0);
            telemetry_->set_personality_profile(0, 0, {});
            co_return;
        }
        current_ = std::move(**loaded);
        const auto removed = redact_profile(current_);
        if (removed > 0) {
            telemetry_->personality_redaction(removed);
            tel::Debug("brain: personality redacted {} item(s) before the prompt", removed);
        }
        telemetry_->personality_profile_load(current_.version.version);
        telemetry_->set_personality_profile(current_.version.version, current_.examples.size(),
                                            current_.version.approved_at);
        tel::Info("brain: personality loaded version={} examples={}", current_.version.version,
                  current_.examples.size());
        co_return;
    }

    [[nodiscard]] const core::PersonalityProfile& profile() const override { return current_; }

    [[nodiscard]] std::string_view system_prompt(std::string_view base) const override {
        return current_.version.version == 0 ? base : current_.version.system_prompt;
    }

    [[nodiscard]] std::vector<core::StyleExample> style_examples(core::MoodLabel label) const override {
        std::vector<core::StyleExample> selected = current_.examples;
        const auto wanted = core::mood_label_name(label);
        /* Stable, so the approval order survives inside each rank: the section reads as the operator approved it. */
        std::ranges::stable_sort(selected, [wanted](const core::StyleExample& left, const core::StyleExample& right) {
            return mood_rank(left.mood, wanted) < mood_rank(right.mood, wanted);
        });
        if (selected.size() > kMaxStyleExamples) selected.resize(kMaxStyleExamples);
        return selected;
    }

private:
    /* The one Warn a missing profile produces, and the state the reply is built from: the configured persona with
       no examples. A previous version is dropped, never kept — a profile that cannot be read now is not one the
       reply may still use. */
    void warn(std::string_view why, const core::TraceId& trace_id) {
        use_fallback();
        const core::Error error{core::ErrorCode::personality_data_unavailable, std::string{why}, trace_id};
        tel::Warn("brain: personality unavailable trace_id={} code={} ({}) — {}; {}", trace_id,
                  static_cast<int>(error.code), error.code_name(), error.message, kFallbackNote);
    }

    void use_fallback() { current_ = core::PersonalityProfile{}; }

    std::shared_ptr<core::IMemoryStore> store_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    core::PersonalityProfile current_;
};

} // namespace

std::unique_ptr<IPersonalityEngine> create_personality_engine(std::shared_ptr<core::IMemoryStore> store,
                                                              std::shared_ptr<core::ITelemetry> telemetry) {
    return std::make_unique<PersonalityEngine>(std::move(store), std::move(telemetry));
}

} // namespace aw::smlq_sfw::brain
