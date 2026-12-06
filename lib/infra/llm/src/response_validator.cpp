#include "response_validator.hpp"

#include "telemetry/logger.hpp"

#include <fmt/core.h>
#include <nlohmann/json.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;
namespace aw::smlq_sfw::infra::llm {
namespace {

/* Every rejection is one stable code and one logged line; the message names what was wrong, never the content
   (a reply is the husband's business, and a prompt may be anything). */
std::expected<core::llm::GenerateResponse, core::Error> reject(const core::TraceId& trace_id, const char* what) {
    tel::Error("llm: rejecting completion trace_id={}: {}", trace_id, what);
    return std::unexpected(core::Error(core::ErrorCode::llm_invalid_response, what, trace_id));
}

/* The code an HTTP status maps to. 429 is the rate limit; 408 and 5xx are the server's own transient trouble;
   anything else that is not 2xx is a request this client will keep getting wrong. */
core::ErrorCode status_code(std::int64_t status) {
    if (status == 429) return core::ErrorCode::llm_rate_limited;
    if (status == 408 || status >= 500) return core::ErrorCode::llm_unavailable;
    return core::ErrorCode::llm_invalid_response;
}

constexpr std::size_t kMaxReplyBytes = 16384; /* 4096 UTF-8 characters, the schema's maxLength, in bytes */
constexpr std::size_t kMaxActions = 4;
constexpr std::size_t kMaxPromptBytes = 512;

/* `kind` as the schema names it, or empty for a value the schema does not have. */
std::optional<core::llm::ActionKind> action_kind(const std::string& kind) {
    if (kind == "none") return core::llm::ActionKind::none;
    if (kind == "image") return core::llm::ActionKind::image;
    if (kind == "voice") return core::llm::ActionKind::voice;
    return std::nullopt;
}

} // namespace

std::expected<core::llm::GenerateResponse, core::Error> validate_completion(const HttpResponse& response,
                                                                            const core::TraceId& trace_id) {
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
        return reject(trace_id, "completion envelope has no choices[0]");
    }
    const auto& choice = envelope.at("choices").at(0);
    const auto finish = choice.value("finish_reason", std::string{});
    if (!choice.contains("message") || !choice.at("message").is_object()) {
        return reject(trace_id, "completion has no message object");
    }
    const auto& message = choice.at("message");
    if (!message.contains("content") || !message.at("content").is_string()) {
        return reject(trace_id, "completion has no string message.content");
    }
    /* The server returns 200 with empty content when max_tokens ends the reply before any JSON was emitted
       (the thinking consumed the budget). Report the cut, not a parse error on an empty string. */
    if (finish == "length") return reject(trace_id, "reply cut by max_tokens before it was complete");

    const auto payload = json::parse(message.at("content").get<std::string>(), nullptr, false);
    if (payload.is_discarded() || !payload.is_object()) return reject(trace_id, "content is not a JSON object");
    if (payload.size() != 2 || !payload.contains("reply") || !payload.contains("actions")) {
        return reject(trace_id, "content must have exactly the keys reply and actions");
    }
    if (!payload.at("reply").is_string()) return reject(trace_id, "reply is not a string");
    std::string reply_text = payload.at("reply").get<std::string>();
    if (reply_text.empty() || reply_text.size() > kMaxReplyBytes)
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
        const auto kind = action_kind(action.at("kind").get<std::string>());
        if (!kind) return reject(trace_id, "action kind is not none, image or voice");
        std::string prompt;
        if (action.contains("prompt")) {
            if (!action.at("prompt").is_string() || action.at("prompt").get<std::string>().size() > kMaxPromptBytes) {
                return reject(trace_id, "action prompt is not a string of at most 512 bytes");
            }
            prompt = action.at("prompt").get<std::string>();
        }
        parsed.push_back(core::llm::ReplyAction{*kind, std::move(prompt)});
    }

    core::llm::GenerateResponse out;
    out.reply = std::move(reply_text);
    out.actions = std::move(parsed);
    if (envelope.contains("usage") && envelope.at("usage").is_object()) {
        out.prompt_tokens = envelope.at("usage").value("prompt_tokens", 0);
        out.completion_tokens = envelope.at("usage").value("completion_tokens", 0);
    }
    tel::Debug("llm: completion ok trace_id={} prompt_tokens={} completion_tokens={} actions={}", trace_id,
               out.prompt_tokens, out.completion_tokens, out.actions.size());
    return out;
}

} // namespace aw::smlq_sfw::infra::llm
