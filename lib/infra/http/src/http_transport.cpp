/** @file http_transport.cpp libcurl easy handle per call; NOSIGNAL; deadline -> http_timeout */

#include "http/http_transport.hpp"

#include "response_body_cap.hpp"

#include "telemetry/logger.hpp"

#include <curl/curl.h>
#include <fmt/core.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::infra::http {
namespace {

/* libcurl hands over decompressed bytes, so the ceiling applies to what the server inflated to, not to what it
   sent. Returning a short count is libcurl's only failure signal from a write callback. */
size_t append_body(char* data, size_t size, size_t count, void* context) {
    return append_capped(*static_cast<std::string*>(context), data, size * count, kMaxResponseBodyBytes);
}

/* libcurl's global state, started once per process. curl_global_init is thread-safe to call repeatedly but
   is documented to be made before any thread is created; the first request is long after main() started, which
   is the one arrangement libcurl accepts in practice, and the function-local static serialises the callers.
   There is deliberately no curl_global_cleanup: the process owns libcurl until exit, and the cleanup would have
   to be sequenced after every easy handle is destroyed, which is the static destruction order problem. */
bool curl_started() {
    static const bool started = curl_global_init(CURL_GLOBAL_DEFAULT) == CURLE_OK;
    return started;
}

class CurlTransport final : public IHttpTransport {
public:
    std::expected<HttpResponse, core::Error> post(HttpRequest request) override {
        const auto fail = [&request](core::ErrorCode code, std::string what) {
            tel::Error("http: transport failed trace_id={} code={}: {}", request.trace_id,
                       core::Error{code, what}.code_name(), what);
            return std::unexpected(core::Error(code, std::move(what), request.trace_id));
        };
        std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl{curl_easy_init(), curl_easy_cleanup};
        if (!curl) return fail(core::ErrorCode::http_unavailable, "curl_easy_init failed");
        /* The caller's media type, verbatim: a multipart body names the boundary its parts were built with, and only
           the caller knows it. */
        const std::string header = "Content-Type: " + request.content_type;
        std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers{curl_slist_append(nullptr, header.c_str()),
                                                                            curl_slist_free_all};
        if (!headers) return fail(core::ErrorCode::http_unavailable, "curl_slist_append failed");

        /* Every option is checked. A rejected option is silent — libcurl keeps the default, so a misspelled or
           unsupported value would leave the handle with no deadline or with a proxy nobody configured — and the
           first failure is the one that gets reported, because the ones after it are usually its symptoms. */
        CURLcode setup_error = CURLE_OK;
        const auto set = [&curl, &setup_error](CURLoption option, auto value) {
            if (setup_error != CURLE_OK) return;
            setup_error = curl_easy_setopt(curl.get(), option, value);
        };
        /* libcurl's C API takes a long for a millisecond timeout and writes exactly that wide. */
        // NOLINTNEXTLINE(google-runtime-int) — the C API's parameter type, not a choice this file makes
        const auto millis = [](std::chrono::milliseconds timeout) { return static_cast<long>(timeout.count()); };

        std::string response;
        set(CURLOPT_URL, request.url.c_str());
        set(CURLOPT_HTTPHEADER, headers.get());
        set(CURLOPT_POSTFIELDS, request.body.c_str());
        set(CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(request.body.size()));
        set(CURLOPT_WRITEFUNCTION, append_body);
        set(CURLOPT_WRITEDATA, &response);
        set(CURLOPT_CONNECTTIMEOUT_MS, millis(request.connect_timeout));
        set(CURLOPT_TIMEOUT_MS, millis(request.total_timeout));
        /* No signal handlers: the process installs its own (platform::reset_signal_handlers_to_default), and a
           DNS resolve that used SIGLONGJMP would race them. */
        set(CURLOPT_NOSIGNAL, 1L);
        set(CURLOPT_ACCEPT_ENCODING, ""); /* let the server gzip; libcurl inflates into the capped buffer */
        /* The process reads exactly one environment variable, SMLQ_CONFIG_PATH, and names no proxy for the model
           transport; libcurl reads http_proxy/HTTPS_PROXY/ALL_PROXY on its own, so an inherited one would route a
           completion, and the husband's messages, through a third party. An empty proxy plus the NOPROXY wildcard
           is libcurl's documented force-direct pair. */
        set(CURLOPT_PROXY, "");
        set(CURLOPT_NOPROXY, "*");

        if (setup_error != CURLE_OK) {
            return fail(core::ErrorCode::http_unavailable,
                        fmt::format("curl_easy_setopt: {}", curl_easy_strerror(setup_error)));
        }

        const auto result = curl_easy_perform(curl.get());
        if (result != CURLE_OK) {
            /* The deadline is the one failure a retry only makes longer, so it is named apart from the rest. */
            const auto code =
                result == CURLE_OPERATION_TIMEDOUT ? core::ErrorCode::http_timeout : core::ErrorCode::http_unavailable;
            return fail(code, fmt::format("curl: {}", curl_easy_strerror(result)));
        }
        /* libcurl's C API writes a long here; a wider type would be written past. */
        // NOLINTNEXTLINE(google-runtime-int)
        long status = 0;
        curl_easy_getinfo(curl.get(), CURLINFO_RESPONSE_CODE, &status);
        return HttpResponse{status, std::move(response)};
    }
};

} // namespace

std::shared_ptr<IHttpTransport> make_curl_transport() {
    if (!curl_started()) {
        tel::Error("http: curl_global_init failed");
        return {};
    }
    return std::make_shared<CurlTransport>();
}

} // namespace aw::smlq_sfw::infra::http
