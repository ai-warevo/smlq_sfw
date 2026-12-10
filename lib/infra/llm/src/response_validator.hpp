/** @file response_validator.hpp The private seam between the LLM transport and the client: validate_completion()
    turns a 2xx envelope into GenerateResponse and every other status or malformed shape into a core::Error with
    the code the handler branches on, split out so the shapes are pinned without a transport. */

#ifndef INFRA_LLM_RESPONSE_VALIDATOR_HPP
#define INFRA_LLM_RESPONSE_VALIDATOR_HPP

/* Private to the LLM adapter: the envelope → GenerateResponse step, on its own so a test can pin it against
   the live llama.cpp shapes without a transport. */

#include "core/llm/illm_client.hpp"
#include "core/types.hpp"
#include "http/http_transport.hpp"

#include <expected>

namespace aw::smlq_sfw::infra::llm {

/* A 2xx envelope, validated. Every other status and every malformed shape is an Error, logged before return.
   The distinctions the handler branches on:
     - 429                      → llm_rate_limited
     - 408 and 5xx              → llm_unavailable
     - other 4xx, bad JSON, a turn cut by max_tokens (finish_reason "length"), a malformed call,
       an empty turn            → llm_invalid_response
   The server answers 200 with an empty `content` when the token budget ends mid-thought, so `finish_reason`,
   not the status, tells a complete turn from a cut one. A turn is a plain text reply, a tool-call turn, or both. */
[[nodiscard]] std::expected<core::llm::GenerateResponse, core::Error>
validate_completion(const http::HttpResponse& response, const core::TraceId& trace_id);

/* A 2xx envelope of a schema request (`GenerateRequest.response_schema != reply`), validated as far as the transport
   may: the status and the cut are checked exactly as above and the answer must be one JSON object, which is handed
   back in `GenerateResponse::text`. What that object holds — the facts array, its bounds, the confidence range — is
   the caller's schema and stays the caller's check. */
[[nodiscard]] std::expected<core::llm::GenerateResponse, core::Error>
validate_schema_completion(const http::HttpResponse& response, const core::TraceId& trace_id);

/* The code an HTTP status maps to, shared with the embedding validator so the two servers cannot drift. */
[[nodiscard]] core::ErrorCode status_code(std::int64_t status);

} // namespace aw::smlq_sfw::infra::llm

#endif // INFRA_LLM_RESPONSE_VALIDATOR_HPP
