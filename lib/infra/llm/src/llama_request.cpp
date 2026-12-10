/** @file llama_request.cpp /v1/chat/completions body with the reply, the facts or the mood JSON Schema */

#include "llm/llama_client.hpp"

#include "telemetry/logger.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>

namespace aw::smlq_sfw::infra::llm {

/* The three schemas the client owns, because they are the wire contract and nobody else writes one: the reply object
   of docs/ARCHITECTURE.md § Event Flow, the extraction's facts array (§ Facts) and the mood proposal (§ Mood). The
   caller names one; the handler range-checks the facts and the mood answers against the same bounds. */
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

/* A proposal, not a claim: three numbers, each at most the whole range of its component, so a server that ignores the
   schema cannot answer a five-point swing. The engine clamps the state the deltas move, and brain refuses a field
   outside these bounds rather than clamping it. */
nlohmann::json mood_schema() {
    using nlohmann::json;
    const json component = {{"type", "number"}, {"minimum", -1}, {"maximum", 1}};
    return {{"type", "object"},
            {"additionalProperties", false},
            {"required", json::array({"valence_delta", "arousal_delta", "energy_delta"})},
            {"properties", {{"valence_delta", component}, {"arousal_delta", component}, {"energy_delta", component}}}};
}

} // namespace

std::string make_chat_completion_body(const core::llm::GenerateRequest& request, const LlamaClientOptions& options) {
    using nlohmann::json;
    /* Sent so the server constrains decoding to it: a reply inside the object, or one strict schema answer. llama.cpp
       accepts the OpenAI `json_schema` form; `strict` is harmless where ignored. The name is what the mock's mappings
       select on, so it has to follow the schema. */
    const char* name = "reply";
    json schema = reply_schema();
    switch (request.response_schema) {
    case core::llm::ResponseSchema::facts:
        name = "facts";
        schema = facts_schema();
        break;
    case core::llm::ResponseSchema::mood:
        name = "mood";
        schema = mood_schema();
        break;
    case core::llm::ResponseSchema::reply:
        break;
    }
    /* A caller's bound narrows the configured output reserve and never widens it: three numbers need 64 tokens, and a
       reply keeps the 1,024 docs/ARCHITECTURE.md § Event Flow states. */
    const auto max_tokens = request.bound && request.bound->max_tokens > 0
                                ? std::min(request.bound->max_tokens, options.max_tokens)
                                : options.max_tokens;
    json messages = json::array();
    for (const auto& message : request.messages)
        messages.push_back({{"role", message.role}, {"content", message.content}});
    const json body = {
        {"model", options.model},
        {"messages", std::move(messages)},
        {"temperature", options.temperature},
        {"top_p", options.top_p},
        {"max_tokens", max_tokens},
        {"stream", false},
        {"response_format",
         {{"type", "json_schema"}, {"json_schema", {{"name", name}, {"strict", true}, {"schema", schema}}}}}};
    return body.dump();
}

} // namespace aw::smlq_sfw::infra::llm
