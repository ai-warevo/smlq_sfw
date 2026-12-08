/** @file llama_request.cpp /v1/chat/completions body with the reply JSON Schema */

#include "llm/llama_client.hpp"

#include "telemetry/logger.hpp"

#include <nlohmann/json.hpp>

namespace aw::smlq_sfw::infra::llm {

std::string make_chat_completion_body(const core::llm::GenerateRequest& request, const LlamaClientOptions& options) {
    using nlohmann::json;
    /* The reply schema of docs/ARCHITECTURE.md § Event Flow, sent so the server constrains decoding to it.
       llama.cpp accepts the OpenAI `json_schema` form; `strict` is harmless where ignored. */
    const json action_schema = {{"type", "object"},
                                {"additionalProperties", false},
                                {"required", json::array({"kind"})},
                                {"properties",
                                 {{"kind", {{"type", "string"}, {"enum", json::array({"none", "image", "voice"})}}},
                                  {"prompt", {{"type", "string"}, {"maxLength", 512}}}}}};
    const json schema = {{"type", "object"},
                         {"additionalProperties", false},
                         {"required", json::array({"reply", "actions"})},
                         {"properties",
                          {{"reply", {{"type", "string"}, {"minLength", 1}, {"maxLength", 4096}}},
                           {"actions", {{"type", "array"}, {"maxItems", 4}, {"items", action_schema}}}}}};
    json messages = json::array();
    for (const auto& message : request.messages)
        messages.push_back({{"role", message.role}, {"content", message.content}});
    const json body = {
        {"model", options.model},
        {"messages", std::move(messages)},
        {"temperature", options.temperature},
        {"top_p", options.top_p},
        {"max_tokens", options.max_tokens},
        {"stream", false},
        {"response_format",
         {{"type", "json_schema"}, {"json_schema", {{"name", "reply"}, {"strict", true}, {"schema", schema}}}}}};
    return body.dump();
}

} // namespace aw::smlq_sfw::infra::llm
