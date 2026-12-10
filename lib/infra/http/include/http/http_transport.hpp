/** @file http_transport.hpp IHttpTransport: one blocking POST; make_curl_transport (libcurl) */

#ifndef INFRA_HTTP_HTTP_TRANSPORT_HPP
#define INFRA_HTTP_HTTP_TRANSPORT_HPP

/* One blocking HTTP POST, and nothing else: no retries, no JSON, no coroutine. It runs on an HttpWorker thread,
   never on a pool worker. An interface so a client's tests drive it with scripted replies.

   Generic on purpose: the LLM adapter was its first caller, the speech adapter is what made a module of it. What the
   body means — a chat completion, a multipart audio file — is the caller's, and so is the media type it is sent as. */

#include "core/error.hpp"
#include "core/types.hpp"

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>

namespace aw::smlq_sfw::infra::http {

struct HttpResponse {
    std::int64_t status = 0;
    std::string body;
};

/* One POST as it arrives at the transport. Every field is spelled here rather than passed positionally: two clients
   send two media types, and a `Content-Type` that swapped places with a timeout would be a silent bug. */
struct HttpRequest {
    std::string url;
    std::string body;
    /* What the body is. A multipart body names its own boundary here, the same one its parts are built with. */
    std::string content_type = "application/json";
    std::chrono::milliseconds connect_timeout{2000};
    std::chrono::milliseconds total_timeout{45000};
    core::TraceId trace_id;
};

class IHttpTransport {
public:
    virtual ~IHttpTransport() = default;
    /* Fails only when no HTTP response arrived (DNS, connect, reset, deadline); an HTTP error status is a
       successful response with that status, for the caller to classify. A failure carries `http_timeout` when a
       deadline was what ended it and `http_unavailable` otherwise; turning either into its own vocabulary is the
       caller's, because the transport belongs to no one client. */
    [[nodiscard]] virtual std::expected<HttpResponse, core::Error> post(HttpRequest request) = 0;
};

/* libcurl, initialised once per process by the first call. Returns null when libcurl could not start. */
[[nodiscard]] std::shared_ptr<IHttpTransport> make_curl_transport();

} // namespace aw::smlq_sfw::infra::http

#endif // INFRA_HTTP_HTTP_TRANSPORT_HPP
