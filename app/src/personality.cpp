/** @file personality.cpp --approve-personality's command: read, validate, redact and append one profile version */

#include "app/personality.hpp"

#include "app/runtime.hpp"
#include "brain/personality.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/trace_id.hpp"
#include "storage/memory_store_factory.hpp"
#include "telemetry/logger.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::app {

namespace {

/* The file as text. A path that is not a readable regular file, or one past the documented ceiling, is refused
   before it is read whole: a log or a database named by mistake is not a profile. */
std::expected<std::string, core::Error> read_profile_file(const std::string& path) {
    std::error_code ignored;
    if (!std::filesystem::is_regular_file(path, ignored)) {
        return std::unexpected(
            core::Error{core::ErrorCode::config_read_fail, fmt::format("cannot read the profile '{}'", path)});
    }
    if (const auto size = std::filesystem::file_size(path, ignored); ignored || size > kMaxProfileFileBytes) {
        return std::unexpected(
            core::Error{core::ErrorCode::config_read_fail,
                        fmt::format("the profile '{}' exceeds {} bytes", path, kMaxProfileFileBytes)});
    }
    std::ifstream file{path, std::ios::binary};
    if (!file.is_open()) {
        return std::unexpected(
            core::Error{core::ErrorCode::config_read_fail, fmt::format("cannot read the profile '{}'", path)});
    }
    std::string text{std::istreambuf_iterator<char>{file}, std::istreambuf_iterator<char>{}};
    return text;
}

/* The one refusal shape this file uses: the message names the setting, never the text it holds. */
std::unexpected<core::Error> refuse(core::ErrorCode code, std::string message) {
    return std::unexpected(core::Error{code, std::move(message)});
}

/* A mood tag is one of the three labels the engine derives, spelled by `core::mood_label_name` — the same table the
   metric and the log use, so the approval and the lookup can never disagree about how a label is written. `error` is
   not a tag: it is what a refused proposal is counted as, never a mood an example may be approved for. */
bool is_mood_tag(std::string_view mood) {
    constexpr std::array kTags{core::MoodLabel::sad, core::MoodLabel::neutral, core::MoodLabel::happy};
    return std::ranges::any_of(kTags, [mood](core::MoodLabel label) { return core::mood_label_name(label) == mood; });
}

/* One example: a bare string (the untagged form every earlier profile used) or an object `{text, mood}`, two keys and
   no others, where the mood is one of the three labels. The text validation is the same for both forms and runs after
   the shape, so a malformed object is named as such rather than as an empty example. */
std::expected<core::StyleExample, core::Error> parse_example(const nlohmann::json& item) {
    core::StyleExample example;
    if (item.is_string()) {
        example.text = item.get<std::string>();
    } else if (item.is_object()) {
        for (const auto& [key, value] : item.items()) {
            if (key != "text" && key != "mood") {
                return refuse(core::ErrorCode::config_invalid, fmt::format("an example has an unknown key '{}'", key));
            }
        }
        const auto text = item.find("text");
        if (text == item.end() || !text->is_string()) {
            return refuse(core::ErrorCode::config_invalid, "an example's text must be a string");
        }
        const auto mood = item.find("mood");
        if (mood == item.end() || !mood->is_string()) {
            return refuse(core::ErrorCode::config_invalid, "an example's mood must be a string");
        }
        example.text = text->get<std::string>();
        example.mood = mood->get<std::string>();
        if (!is_mood_tag(example.mood)) {
            return refuse(core::ErrorCode::config_invalid, "an example's mood must be sad, neutral or happy");
        }
    } else {
        return refuse(core::ErrorCode::config_invalid, "every example must be a string or an object of text and mood");
    }
    if (example.text.empty()) return refuse(core::ErrorCode::config_invalid, "an example is empty");
    if (example.text.size() > kMaxProfileExampleBytes) {
        return refuse(core::ErrorCode::config_invalid,
                      fmt::format("an example exceeds {} bytes", kMaxProfileExampleBytes));
    }
    return example;
}

/* `{"system_prompt": "...", "examples": ["...", {"text": "...", "mood": "sad"}, ...]}`: two keys, no others, so a
   typo fails by name instead of silently storing a profile without its examples. The version and the approval time are
   the store's, not the file's: an operator supplies the persona, the command supplies the audit. */
std::expected<core::PersonalityProfile, core::Error> parse_profile(std::string_view text) {
    nlohmann::json document;
    try {
        document = nlohmann::json::parse(text);
    } catch (const nlohmann::json::parse_error& error) {
        /* The parser's own message quotes the input and the input is an operator's private text: the byte offset is
           all a log may carry. */
        return refuse(core::ErrorCode::config_parse_fail,
                      fmt::format("the profile is not valid JSON at byte {}", error.byte));
    }
    if (!document.is_object()) return refuse(core::ErrorCode::config_invalid, "the profile must be a JSON object");
    for (const auto& [key, value] : document.items()) {
        if (key != "system_prompt" && key != "examples") {
            return refuse(core::ErrorCode::config_invalid, fmt::format("unknown key '{}'", key));
        }
    }

    core::PersonalityProfile profile;
    const auto prompt = document.find("system_prompt");
    if (prompt == document.end() || !prompt->is_string()) {
        return refuse(core::ErrorCode::config_invalid, "system_prompt must be a string");
    }
    profile.version.system_prompt = prompt->get<std::string>();
    if (profile.version.system_prompt.empty()) {
        return refuse(core::ErrorCode::config_invalid, "system_prompt is empty");
    }
    if (profile.version.system_prompt.size() > kMaxProfilePromptBytes) {
        return refuse(core::ErrorCode::config_invalid,
                      fmt::format("system_prompt exceeds {} bytes", kMaxProfilePromptBytes));
    }

    const auto examples = document.find("examples");
    if (examples == document.end()) return profile;
    if (!examples->is_array()) {
        return refuse(core::ErrorCode::config_invalid,
                      "examples must be an array of strings or objects of text and mood");
    }
    if (examples->size() > brain::kMaxStoredStyleExamples) {
        return refuse(core::ErrorCode::config_invalid, fmt::format("examples has {} items; at most {}",
                                                                   examples->size(), brain::kMaxStoredStyleExamples));
    }
    for (const auto& item : *examples) {
        auto example = parse_example(item);
        if (!example) return std::unexpected(example.error());
        profile.examples.push_back(std::move(*example));
    }
    return profile;
}

} // namespace

int approve_personality(const core::Config& config, const std::string& path) {
    auto text = read_profile_file(path);
    if (!text) {
        tel::Critical("app: personality refused [{}]: {}", text.error().code_name(), text.error().message);
        return kExitConfig;
    }
    auto profile = parse_profile(*text);
    if (!profile) {
        tel::Critical("app: personality refused [{}]: {}", profile.error().code_name(), profile.error().message);
        return kExitConfig;
    }
    /* Before anything is stored: a phone number in an approved example would otherwise live in the database and
       reach every later prompt. */
    const auto removed = brain::redact_profile(*profile);

    /* The store that will read it is the running bot's, so the same file. An approval with no database is a
       start-up failure, not a bad profile. */
    auto store = infra::storage::create_memory_store(config.storage.path, std::make_shared<core::ITelemetry>());
    if (!store) {
        tel::Critical("app: personality database unavailable [{}]: {}", store.error().code_name(),
                      store.error().message);
        return kExitFatal;
    }
    core::RandomTraceIdSource trace_id;
    auto current = (*store)->current_personality(trace_id()).result();
    if (!current) {
        tel::Error("app: personality read failed [{}]: {}", current.error().code_name(), current.error().message);
        return kExitFatal;
    }
    std::int64_t next_version = 1;
    if (current->has_value()) next_version = (*current).value().version.version + 1;
    profile->version.version = next_version;
    profile->version.approved_at = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
    auto saved = (*store)->save_personality_profile(trace_id(), profile->version, profile->examples).result();
    if (!saved) {
        tel::Error("app: personality approval failed version={} [{}]: {}", profile->version.version,
                   saved.error().code_name(), saved.error().message);
        return kExitFatal;
    }
    /* One record: what the operator needs to confirm the approval. The persona and the examples never reach it. */
    tel::Info("app: personality approved version={} examples={} redacted={}", profile->version.version,
              profile->examples.size(), removed);
    return kExitOk;
}

} // namespace aw::smlq_sfw::app
