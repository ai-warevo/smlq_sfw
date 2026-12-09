/** @file llama_request.cpp /v1/chat/completions body with the reply or the facts JSON Schema */

#include "llm/llama_client.hpp"

#include "telemetry/logger.hpp"

#include <nlohmann/json.hpp>

namespace aw::smlq_sfw::infra::llm {

/* The two schemas the client owns, because they are the wire contract and nobody else writes one: the reply object of
   docs/ARCHITECTURE.md § Event Flow and the extraction's facts array (§ Facts). The caller names one; the handler
   range-checks the facts answer against the same bounds. */
namespace {

nlohmann::json reply_schema() {
    using nlohmann::json;
    const json action_schema = {{"type", "object"},
                                {"additionalProperties", false},
                                {"required", json::array({"kind"})},
                                {"properties",
                                 {{"kind", {{"type", "string"}, {"enum", json::array({"none", "image", "voice"})}}},
                                  {"prompt", {{"type", "string"}, {"maxLength", 512}}}}}};
    return {{"type", "object"},
            {"additionalProperties", false},
            {"required", json::array({"reply", "actions"})},
            {"properties",
             {{"reply", {{"type", "string"}, {"minLength", 1}, {"maxLength", 4096}}},
              {"actions", {{"type", "array"}, {"maxItems", 4}, {"items", action_schema}}}}}};
}

nlohmann::json facts_schema() {
    using nlohmann::json;
    return {{"type", "object"},
            {"additionalProperties", false},
            {"required", json::array({"facts"})},
            {"properties",
             {{"facts",
               {{"type", "array"},
                {"maxItems", 3},
                {"items",
                 {{"type", "object"},
                  {"additionalProperties", false},
                  {"required", json::array({"key", "value", "confidence"})},
                  {"properties",
                   {{"key", {{"type", "string"}, {"minLength", 1}, {"maxLength", 64}}},
                    {"value", {{"type", "string"}, {"minLength", 1}, {"maxLength", 512}}},
                    {"confidence", {{"type", "number"}, {"minimum", 0}, {"maximum", 1}}}}}}}}}}}};
}

} // namespace

std::string make_chat_completion_body(const core::llm::GenerateRequest& request, const LlamaClientOptions& options) {
    using nlohmann::json;
    /* Sent so the server constrains decoding to it: a reply inside the object, or one strict schema answer. llama.cpp
       accepts the OpenAI `json_schema` form; `strict` is harmless where ignored. */
    const bool facts = request.response_schema == core::llm::ResponseSchema::facts;
    const json schema = facts ? facts_schema() : reply_schema();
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
         {{"type", "json_schema"},
          {"json_schema", {{"name", facts ? "facts" : "reply"}, {"strict", true}, {"schema", schema}}}}}};
    return body.dump();
}

} // namespace aw::smlq_sfw::infra::llm
