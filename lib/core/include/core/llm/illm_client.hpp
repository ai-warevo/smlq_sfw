/** @file illm_client.hpp ILLMClient::generate — a query, never a bus message; GenerateRequest/Response, ActionKind */

#ifndef CORE_LLM_ILLM_CLIENT_HPP
#define CORE_LLM_ILLM_CLIENT_HPP

/* The LLM as a query on an injected interface: a Brain handler asks for a reply and gets a value or an Error, and
   never sees a socket, a URL or JSON. The HTTP adapter in infra/llm implements it; Beta 1 adds `embed` here. */

#include "core/error.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace aw::smlq_sfw::core::llm {

/* One turn of a chat in OpenAI chat format: `role` is "system", "user" or "assistant". */
struct ChatMessage {
    std::string role;
    std::string content;
};

struct GenerateRequest {
    TraceId trace_id;
    std::vector<ChatMessage> messages;
};

/* The validated reply. `actions` is what the model asked for; Alpha 2 reads `reply` and logs the rest, and the
   image and voice kinds become real work in RC 1. */
enum class ActionKind : std::uint8_t { none, image, voice };

struct ReplyAction {
    ActionKind kind = ActionKind::none;
    std::string prompt; /* present only for image and voice */
};

struct GenerateResponse {
    std::string reply;
    std::vector<ReplyAction> actions;
    /* From the server's usage block, for the log and the metrics. */
    std::int32_t prompt_tokens = 0;
    std::int32_t completion_tokens = 0;
};

class ILLMClient {
public:
    virtual ~ILLMClient() = default;
    /* One chat completion. Transient transport failures are retried inside; the caller sees the final outcome.
       Throws OperationCanceledException when `cancel` fires before a reply is ready. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<GenerateResponse, Error>>
    generate(GenerateRequest request, aw::tpl::threading::CancellationToken cancel) = 0;
};

} // namespace aw::smlq_sfw::core::llm

#endif // CORE_LLM_ILLM_CLIENT_HPP
