#ifndef INFRA_LLM_RESPONSE_VALIDATOR_HPP
#define INFRA_LLM_RESPONSE_VALIDATOR_HPP

/* Private to the LLM adapter: the envelope → GenerateResponse step, on its own so a test can pin it against
   the live llama.cpp shapes without a transport. */

#include "core/llm/illm_client.hpp"
#include "core/types.hpp"
#include "llm/http_transport.hpp"

#include <expected>

namespace aw::smlq_sfw::infra::llm {

/* A 2xx envelope, validated. Every other status and every malformed shape is an Error, logged before return.
   The distinctions the handler branches on:
     - 429                      → llm_rate_limited
     - 408 and 5xx              → llm_unavailable
     - other 4xx, bad JSON, a reply cut by max_tokens (finish_reason "length" with empty content),
       schema violations        → llm_invalid_response
   The server answers 200 with an empty `content` when the token budget ends mid-thought, so `finish_reason`,
   not the status, tells a complete reply from a cut one. */
[[nodiscard]] std::expected<core::llm::GenerateResponse, core::Error>
validate_completion(const HttpResponse& response, const core::TraceId& trace_id);

} // namespace aw::smlq_sfw::infra::llm

#endif // INFRA_LLM_RESPONSE_VALIDATOR_HPP
