/** @file http_transport.hpp IHttpTransport: one blocking POST; make_curl_transport (libcurl) */

#ifndef INFRA_LLM_HTTP_TRANSPORT_HPP
#define INFRA_LLM_HTTP_TRANSPORT_HPP

/* One blocking HTTP POST, and nothing else: no retries, no JSON, no coroutine. It runs on an HttpWorker thread,
   never on a pool worker. An interface so LlamaClient's tests drive it with scripted replies. */

#include "core/error.hpp"
#include "core/types.hpp"

#include <chrono>
#include <cstdint>
#include <expected>
#include <string>

namespace aw::smlq_sfw::infra::llm {

struct HttpResponse {
    std::int64_t status = 0;
    std::string body;
};

class IHttpTransport {
public:
    virtual ~IHttpTransport() = default;
    /* Fails only when no HTTP response arrived (DNS, connect, reset, deadline); an HTTP error status is a
       successful response with that status, for the caller to classify. */
    [[nodiscard]] virtual std::expected<HttpResponse, core::Error> post(std::string url, std::string body,
                                                                        std::chrono::milliseconds connect_timeout,
                                                                        std::chrono::milliseconds total_timeout,
                                                                        core::TraceId trace_id) = 0;
};

/* libcurl, initialised once per process by the first call. Returns null when libcurl could not start. */
[[nodiscard]] std::shared_ptr<IHttpTransport> make_curl_transport();

} // namespace aw::smlq_sfw::infra::llm

#endif // INFRA_LLM_HTTP_TRANSPORT_HPP
