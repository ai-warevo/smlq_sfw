/** @file llama_request.cpp /v1/chat/completions body: the messages, the native `tools` payload or the facts/mood JSON
    Schema, never both; `stream` says whether the server writes the reply as it goes */

#include "llm/llama_client.hpp"

#include "telemetry/logger.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cstddef>
#include <utility>

namespace aw::smlq_sfw::infra::llm {

/* The two schemas a structured side call owns, because they are the wire contract and nobody else writes one: the
   extraction's facts array (docs/MEMORY.md § Facts) and the mood proposal (§ Mood). The caller names one; the handler
   range-checks the answer against the same bounds. The reply is not one of them — a reply turn is plain text or a tool
   call, and `ResponseSchema::reply` sends no `response_format` at all. */
namespace {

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

/* One tool as OpenAI's `tools` array describes it. The parameters travel as the JSON Schema the provider wrote; a
   string that is not one would make the server reject the whole request, so it settles for "any object" instead —
   the provider's own argument check is what actually holds the line. */
nlohmann::json tool_spec(const core::ToolSpec& spec) {
    using nlohmann::json;
    auto parameters = json::parse(spec.parameters_json, nullptr, false);
    if (parameters.is_discarded() || !parameters.is_object()) parameters = json{{"type", "object"}};
    return {
        {"type", "function"},
        {"function", {{"name", spec.name}, {"description", spec.description}, {"parameters", std::move(parameters)}}}};
}

/* One chat turn: its text always, the calls it asked for when it asked, and the id a tool result answers. The template
   in docker/gemma-chat-template.jinja reads exactly these three, and an absent key is the template's "not a call
   turn" — so the two optional keys are merged in rather than written empty. */
nlohmann::json wire_message(const core::llm::ChatMessage& message) {
    using nlohmann::json;
    json wire = {{"role", message.role}, {"content", message.content}};
    if (!message.tool_calls.empty()) {
        json calls = json::array();
        for (const auto& call : message.tool_calls) {
            calls.push_back({{"id", call.id},
                             {"type", "function"},
                             {"function", {{"name", call.name}, {"arguments", call.arguments_json}}}});
        }
        wire.update(json{{"tool_calls", std::move(calls)}});
    }
    if (!message.tool_call_id.empty()) wire.update(json{{"tool_call_id", message.tool_call_id}});
    return wire;
}

} // namespace

std::string make_chat_completion_body(const core::llm::GenerateRequest& request, const LlamaClientOptions& options,
                                      bool stream) {
    using nlohmann::json;
    /* A caller's bound narrows the configured output reserve and never widens it: three numbers need 64 tokens, and a
       reply keeps the 1,024 docs/LLM.md § The reply contract states. */
    const auto max_tokens = request.bound && request.bound->max_tokens > 0
                                ? std::min(request.bound->max_tokens, options.max_tokens)
                                : options.max_tokens;
    json messages = json::array();
    for (const auto& message : request.messages)
        messages.push_back(wire_message(message));
    json body = {{"model", options.model}, {"messages", std::move(messages)}, {"temperature", options.temperature},
                 {"top_p", options.top_p}, {"max_tokens", max_tokens},        {"stream", stream}};
    /* One grammar per request: a tool turn carries the native `tools` payload and no `response_format`, a structured
       side call carries its schema and no tools, and a plain reply carries neither. `parallel_tool_calls` says the
       model may ask for several at once; the loop runs them all. */
    if (!request.tools.empty()) {
        json tools = json::array();
        for (const auto& spec : request.tools)
            tools.push_back(tool_spec(spec));
        body.update(json{{"tools", std::move(tools)}, {"tool_choice", "auto"}, {"parallel_tool_calls", true}});
    } else if (request.response_schema != core::llm::ResponseSchema::reply) {
        const char* name = request.response_schema == core::llm::ResponseSchema::facts ? "facts" : "mood";
        const json schema =
            request.response_schema == core::llm::ResponseSchema::facts ? facts_schema() : mood_schema();
        body.update(
            json{{"response_format", json{{"type", "json_schema"},
                                          {"json_schema", {{"name", name}, {"strict", true}, {"schema", schema}}}}}});
    }
    return body.dump();
}

} // namespace aw::smlq_sfw::infra::llm
