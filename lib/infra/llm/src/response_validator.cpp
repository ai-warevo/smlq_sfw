/** @file response_validator.cpp envelope -> GenerateResponse; finish_reason "length" is a cut reply; a schema answer
    (facts, mood) is one JSON object, handed back as text */

#include "response_validator.hpp"

#include "telemetry/logger.hpp"

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;
namespace aw::smlq_sfw::infra::llm {
namespace {

/* Every rejection is one stable code and one logged line; the message names what was wrong, never the content
   (a reply is the husband's business, and a prompt may be anything). */
core::Error rejected(const core::TraceId& trace_id, const char* what) {
    tel::Error("llm: rejecting completion trace_id={}: {}", trace_id, what);
    return {core::ErrorCode::llm_invalid_response, what, trace_id};
}

std::expected<core::llm::GenerateResponse, core::Error> reject(const core::TraceId& trace_id, const char* what) {
    return std::unexpected(rejected(trace_id, what));
}

/* The schema's maxLength values, counted as JSON Schema counts them: characters. In bytes, 16,384 would let a
   16,384-character ASCII reply through, and 512 would reject a 300-character Cyrillic prompt. */
constexpr std::size_t kMaxReplyChars = 4096;
constexpr std::size_t kMaxActions = 4;
constexpr std::size_t kMaxPromptChars = 512;
/* GenerateResponse stores the counts as int32; anything larger is clamped rather than thrown away. */
constexpr std::int32_t kMaxTokenCount = std::numeric_limits<std::int32_t>::max();

/* Code points of a string json::parse produced (so the UTF-8 is valid): every byte that does not continue a
   sequence starts one. */
std::size_t code_points(std::string_view text) {
    return static_cast<std::size_t>(
        std::ranges::count_if(text, [](char byte) { return (static_cast<unsigned char>(byte) & 0xC0) != 0x80; }));
}

/* `kind` as the schema names it, or empty for a value the schema does not have. */
std::optional<core::llm::ActionKind> action_kind(const std::string& kind) {
    if (kind == "none") return core::llm::ActionKind::none;
    if (kind == "image") return core::llm::ActionKind::image;
    if (kind == "voice") return core::llm::ActionKind::voice;
    return std::nullopt;
}

/* A 2xx envelope's `choices[0]` message: the content and the usage counts, before either answer shape is looked at.
   Both validators start here, so a reply and an extraction cannot disagree about what a refused status, a shortened
   completion or a missing message means. */
struct Completion {
    std::string content;
    std::int32_t prompt_tokens = 0;
    std::int32_t completion_tokens = 0;
};

std::expected<Completion, core::Error> completion(const HttpResponse& response, const core::TraceId& trace_id) {
    using nlohmann::json;
    if (response.status < 200 || response.status >= 300) {
        const auto code = status_code(response.status);
        tel::Error("llm: HTTP {} trace_id={} code={}", response.status, trace_id, core::Error{code, ""}.code_name());
        return std::unexpected(core::Error(code, fmt::format("LLM returned HTTP {}", response.status), trace_id));
    }
    const auto envelope = json::parse(response.body, nullptr, false);
    if (envelope.is_discarded() || !envelope.is_object() || !envelope.contains("choices") ||
        !envelope.at("choices").is_array() || envelope.at("choices").empty() ||
        !envelope.at("choices").at(0).is_object()) {
        return std::unexpected(rejected(trace_id, "completion envelope has no choices[0]"));
    }
    const auto& choice = envelope.at("choices").at(0);
    /* A null is not a missing key to nlohmann's value(): it throws. Only "length" is consulted, so anything but
       a string reads as "not cut". */
    const auto finish = choice.contains("finish_reason") && choice.at("finish_reason").is_string()
                            ? choice.at("finish_reason").get<std::string>()
                            : std::string{};
    if (!choice.contains("message") || !choice.at("message").is_object()) {
        return std::unexpected(rejected(trace_id, "completion has no message object"));
    }
    const auto& message = choice.at("message");
    if (!message.contains("content") || !message.at("content").is_string()) {
        return std::unexpected(rejected(trace_id, "completion has no string message.content"));
    }
    /* The server returns 200 with empty content when max_tokens ends the reply before any JSON was emitted
       (the thinking consumed the budget). Report the cut, not a parse error on an empty string. */
    if (finish == "length")
        return std::unexpected(rejected(trace_id, "reply cut by max_tokens before it was complete"));

    Completion out;
    out.content = message.at("content").get<std::string>();
    /* The usage block feeds the log and the metrics; a missing or null count reads as zero, never as a reason to
       throw the reply away. A count the server sends past the type is clamped rather than narrowed by nlohmann's
       get<int32_t>(), which static_casts: 2^63-1 arrives as -1, and a negative token count is a log line and a
       metric an operator cannot act on. The validator answers with a reply or an Error, never an exception. */
    const auto count = [](const json& usage, const char* key) -> std::int32_t {
        if (!usage.contains(key)) return 0;
        const auto& value = usage.at(key);
        /* Unsigned first: a uint64 past int64's range would read as a signed number it is not. */
        if (value.is_number_unsigned()) {
            const auto raw = value.get<std::uint64_t>();
            return raw > static_cast<std::uint64_t>(kMaxTokenCount) ? kMaxTokenCount : static_cast<std::int32_t>(raw);
        }
        if (!value.is_number_integer()) return 0;
        return static_cast<std::int32_t>(std::clamp<std::int64_t>(value.get<std::int64_t>(), 0, kMaxTokenCount));
    };
    if (envelope.contains("usage") && envelope.at("usage").is_object()) {
        out.prompt_tokens = count(envelope.at("usage"), "prompt_tokens");
        out.completion_tokens = count(envelope.at("usage"), "completion_tokens");
    }
    return out;
}

} // namespace

/* 429 is the rate limit; 408 and 5xx are the server's own transient trouble; anything else that is not 2xx is a
   request this client will keep getting wrong. */
core::ErrorCode status_code(std::int64_t status) {
    if (status == 429) return core::ErrorCode::llm_rate_limited;
    if (status == 408 || status >= 500) return core::ErrorCode::llm_unavailable;
    return core::ErrorCode::llm_invalid_response;
}

std::expected<core::llm::GenerateResponse, core::Error> validate_completion(const HttpResponse& response,
                                                                            const core::TraceId& trace_id) {
    using nlohmann::json;
    auto text = completion(response, trace_id);
    if (!text) return std::unexpected(std::move(text.error()));

    const auto payload = json::parse(text->content, nullptr, false);
    if (payload.is_discarded() || !payload.is_object()) return reject(trace_id, "content is not a JSON object");
    if (payload.size() != 2 || !payload.contains("reply") || !payload.contains("actions")) {
        return reject(trace_id, "content must have exactly the keys reply and actions");
    }
    if (!payload.at("reply").is_string()) return reject(trace_id, "reply is not a string");
    std::string reply_text = payload.at("reply").get<std::string>();
    if (reply_text.empty() || code_points(reply_text) > kMaxReplyChars)
        return reject(trace_id, "reply length is out of range");
    const auto& actions = payload.at("actions");
    if (!actions.is_array() || actions.size() > kMaxActions) {
        return reject(trace_id, "actions is not an array of at most 4");
    }

    std::vector<core::llm::ReplyAction> parsed;
    parsed.reserve(actions.size());
    for (const auto& action : actions) {
        if (!action.is_object() || action.empty() || action.size() > 2 || !action.contains("kind") ||
            !action.at("kind").is_string()) {
            return reject(trace_id, "action is not an object with a string kind");
        }
        /* additionalProperties is false in the schema: a second key is the prompt or nothing. */
        if (action.size() == 2 && !action.contains("prompt")) {
            return reject(trace_id, "action has a key other than kind and prompt");
        }
        const auto kind = action_kind(action.at("kind").get<std::string>());
        if (!kind) return reject(trace_id, "action kind is not none, image or voice");
        std::string prompt;
        if (action.contains("prompt")) {
            if (!action.at("prompt").is_string() ||
                code_points(action.at("prompt").get<std::string>()) > kMaxPromptChars) {
                return reject(trace_id, "action prompt is not a string of at most 512 characters");
            }
            prompt = action.at("prompt").get<std::string>();
        }
        parsed.push_back(core::llm::ReplyAction{*kind, std::move(prompt)});
    }

    core::llm::GenerateResponse out;
    out.reply = std::move(reply_text);
    out.actions = std::move(parsed);
    out.prompt_tokens = text->prompt_tokens;
    out.completion_tokens = text->completion_tokens;
    tel::Debug("llm: completion ok trace_id={} prompt_tokens={} completion_tokens={} actions={}", trace_id,
               out.prompt_tokens, out.completion_tokens, out.actions.size());
    return out;
}

std::expected<core::llm::GenerateResponse, core::Error> validate_schema_completion(const HttpResponse& response,
                                                                                   const core::TraceId& trace_id) {
    using nlohmann::json;
    auto text = completion(response, trace_id);
    if (!text) return std::unexpected(std::move(text.error()));
    /* The transport's whole share of a schema answer: it is one JSON object. What the object must hold is the
       caller's schema and so the caller's check — a facts array and its bounds, three deltas inside their own. */
    const auto answer = json::parse(text->content, nullptr, false);
    if (answer.is_discarded() || !answer.is_object()) return reject(trace_id, "answer is not a JSON object");

    core::llm::GenerateResponse out;
    out.text = std::move(text->content);
    out.prompt_tokens = text->prompt_tokens;
    out.completion_tokens = text->completion_tokens;
    tel::Debug("llm: schema completion ok trace_id={} prompt_tokens={} completion_tokens={}", trace_id,
               out.prompt_tokens, out.completion_tokens);
    return out;
}

} // namespace aw::smlq_sfw::infra::llm
