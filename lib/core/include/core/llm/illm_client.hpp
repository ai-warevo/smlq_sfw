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

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <vector>

namespace aw::smlq_sfw::core::llm {

/* One turn of a chat in OpenAI chat format: `role` is "system", "user" or "assistant". */
struct ChatMessage {
    std::string role;
    std::string content;
};

/* Which schema the server is told to decode to, sent as `response_format`. `reply` is the reply object of
   docs/ARCHITECTURE.md § Event Flow; `facts` is the extraction's `{facts: [{key, value, confidence}]}` and `mood` the
   proposal's `{valence_delta, arousal_delta, energy_delta}`, whose shapes the adapter owns with the reply's. The
   schema is the request's, not the caller's to write: a caller names one, and the three answer shapes stay the
   adapter's contract. */
enum class ResponseSchema : std::uint8_t { reply, facts, mood };

/* The caller's own bound on one call, retries included: the reply keeps the client's configured 45 s and two
   retries, an extraction is one short extra call. Unset on the request, the configured policy applies — a bound can
   narrow it, never widen it. `max_tokens` narrows the configured output reserve the same way; 0 is the unset value
   and keeps it. */
struct GenerateBound {
    std::chrono::milliseconds timeout;
    std::size_t retries = 0;
    std::int32_t max_tokens = 0;
};

struct GenerateRequest {
    TraceId trace_id;
    std::vector<ChatMessage> messages;
    ResponseSchema response_schema = ResponseSchema::reply;
    std::optional<GenerateBound> bound;
};

/* The validated reply. `actions` is what the model asked for; Alpha 2 reads `reply` and logs the rest, and the
   image and voice kinds become real work in RC 1. */
enum class ActionKind : std::uint8_t { none, image, voice };

struct ReplyAction {
    ActionKind kind = ActionKind::none;
    std::string prompt; /* present only for image and voice */
};

struct GenerateResponse {
    /* The reply schema's two fields; both empty for a `facts` request, whose answer the caller parses. */
    std::string reply;
    std::vector<ReplyAction> actions;
    /* A `facts` request's answer: the completion's text, checked to be one JSON object and nothing more. The caller
       owns the schema's own range checks, because they are its business and not the transport's. */
    std::string text;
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
    /* One chat completion, decoded to the schema the request names: a reply arrives in `reply`, a `facts` answer in
       `text`. Transient transport failures are retried inside, under the request's bound or the configured policy;
       the caller sees the final outcome. Throws OperationCanceledException when `cancel` fires before it is ready. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<GenerateResponse, Error>>
    generate(GenerateRequest request, aw::tpl::threading::CancellationToken cancel) = 0;

    /* One embedding, without a retry: an embedding is enrichment, so the next message is cheaper than waiting out a
       second attempt. A vector whose size is not the configured dimension is `embedding_dimension_mismatch`. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<EmbeddingResponse, Error>>
    embed(EmbeddingRequest request) = 0;
};

} // namespace aw::smlq_sfw::core::llm

#endif // CORE_LLM_ILLM_CLIENT_HPP
