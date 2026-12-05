#ifndef CORE_LLM_ILLM_CLIENT_HPP
#define CORE_LLM_ILLM_CLIENT_HPP

#include "core/types.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace aw::smlq_sfw::core::llm {

/* What the model asks for next to its reply — the `kind` of the response schema's action objects
   (PROJECT_CONTEXT "LLM response schema"). The model's string is mapped here once, at the response boundary;
   everything downstream switches on the enum. */
enum class ActionKind : std::uint8_t { none, image, voice };

struct Action {
    ActionKind kind = ActionKind::none;
    std::optional<std::string> prompt; /* present for image and voice: what to generate */
};

struct GenerateRequest {
    TraceId trace_id;
    ChatId chat_id;
    std::string prompt;
    int max_tokens = 1024;
};

struct GenerateResponse {
    TraceId trace_id;
    std::string reply;
    std::vector<Action> actions;
    int prompt_tokens = 0;
    int completion_tokens = 0;
};

class ILLMClient {
public:
    virtual ~ILLMClient() = default;

    /* TODO (Alpha 2): llama.cpp /v1/chat/completions with JSON schema enforcement
    virtual Task<GenerateResponse> generate(const GenerateRequest& req) = 0; */
};

class ITTSClient {
public:
    virtual ~ITTSClient() = default;

    /* TODO (RC 1): Piper TTS /v1/audio/speech → OGG/Opus bytes
    virtual Task<std::vector<std::byte>> synthesize(std::string_view text, TraceId trace_id) = 0; */
};

class IImageClient {
public:
    virtual ~IImageClient() = default;

    /* TODO (RC 1): ComfyUI /prompt workflow submission → image bytes
    virtual Task<std::string> generate_image(std::string_view prompt, TraceId trace_id) = 0; */
};

} // namespace aw::smlq_sfw::core::llm

#endif // CORE_LLM_ILLM_CLIENT_HPP
