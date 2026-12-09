/** @file illm_client.hpp ILLMClient::generate and ::embed — queries, never bus messages; the request and response types */

#ifndef CORE_LLM_ILLM_CLIENT_HPP
#define CORE_LLM_ILLM_CLIENT_HPP

/* The LLM as a query on an injected interface: a Brain handler asks for a reply or an embedding and gets a value or
   an Error, and never sees a socket, a URL or JSON. The HTTP adapter in infra/llm implements it against the reply
   and embedding model servers. */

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

/* One text to embed. The dimension is the client's configured one, not the caller's decision: the model server is
   what answers 768, 1024 or whatever its model produces, and the adapter pins it against llm.embedding_dimension. */
/* ponytail: raw message text, no `search_document:`/`search_query:` prefix — a per-model prefix pair if recall quality binds. */
struct EmbeddingRequest {
    TraceId trace_id;
    std::string input;
};

/* The validated vector and the model name the request named. `model` is the configured llm.embedding_model — the
   name the request sent, which the server's `--alias` echoes — so a stored vector and its query agree by
   construction and a config change is what invalidates the old rows. */
struct EmbeddingResponse {
    std::string model;
    std::vector<float> vector;
};

class ILLMClient {
public:
    virtual ~ILLMClient() = default;
    /* One chat completion. Transient transport failures are retried inside; the caller sees the final outcome.
       Throws OperationCanceledException when `cancel` fires before a reply is ready. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<GenerateResponse, Error>>
    generate(GenerateRequest request, aw::tpl::threading::CancellationToken cancel) = 0;

    /* One embedding, without a retry: an embedding is enrichment, so the next message is cheaper than waiting out a
       second attempt. A vector whose size is not the configured dimension is `embedding_dimension_mismatch`. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<EmbeddingResponse, Error>>
    embed(EmbeddingRequest request) = 0;
};

} // namespace aw::smlq_sfw::core::llm

#endif // CORE_LLM_ILLM_CLIENT_HPP
