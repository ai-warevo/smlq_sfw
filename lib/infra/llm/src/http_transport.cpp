/** @file http_transport.cpp libcurl easy handle per call; NOSIGNAL; deadline -> llm_timeout */

#include "llm/http_transport.hpp"

#include "telemetry/logger.hpp"

#include <curl/curl.h>
#include <fmt/core.h>

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;
namespace aw::smlq_sfw::infra::llm {
namespace {

size_t append_body(char* data, size_t size, size_t count, void* context) {
    static_cast<std::string*>(context)->append(data, size * count);
    return size * count;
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
    std::expected<HttpResponse, core::Error> post(std::string url, std::string body,
                                                  std::chrono::milliseconds connect_timeout,
                                                  std::chrono::milliseconds total_timeout,
                                                  core::TraceId trace_id) override {
        const auto fail = [&trace_id](core::ErrorCode code, std::string what) {
            tel::Error("llm: transport failed trace_id={} code={}: {}", trace_id, core::Error{code, what}.code_name(),
                       what);
            return std::unexpected(core::Error(code, std::move(what), std::move(trace_id)));
        };
        std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> curl{curl_easy_init(), curl_easy_cleanup};
        if (!curl) return fail(core::ErrorCode::llm_unavailable, "curl_easy_init failed");
        std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)> headers{
            curl_slist_append(nullptr, "Content-Type: application/json"), curl_slist_free_all};
        if (!headers) return fail(core::ErrorCode::llm_unavailable, "curl_slist_append failed");

        std::string response;
        curl_easy_setopt(curl.get(), CURLOPT_URL, url.c_str());
        curl_easy_setopt(curl.get(), CURLOPT_HTTPHEADER, headers.get());
        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDS, body.c_str());
        curl_easy_setopt(curl.get(), CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
        curl_easy_setopt(curl.get(), CURLOPT_WRITEFUNCTION, append_body);
        curl_easy_setopt(curl.get(), CURLOPT_WRITEDATA, &response);
        curl_easy_setopt(curl.get(), CURLOPT_CONNECTTIMEOUT_MS, static_cast<long>(connect_timeout.count()));
        curl_easy_setopt(curl.get(), CURLOPT_TIMEOUT_MS, static_cast<long>(total_timeout.count()));
        /* No signal handlers: the process installs its own (platform::reset_signal_handlers_to_default), and a
           DNS resolve that used SIGLONGJMP would race them. */
        curl_easy_setopt(curl.get(), CURLOPT_NOSIGNAL, 1L);
        curl_easy_setopt(curl.get(), CURLOPT_ACCEPT_ENCODING, ""); /* let the server gzip; libcurl inflates */

        const auto result = curl_easy_perform(curl.get());
        if (result != CURLE_OK) {
            /* The deadline is the one failure a retry only makes longer, so it is named apart from the rest. */
            const auto code =
                result == CURLE_OPERATION_TIMEDOUT ? core::ErrorCode::llm_timeout : core::ErrorCode::llm_unavailable;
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
        tel::Error("llm: curl_global_init failed");
        return {};
    }
    return std::make_shared<CurlTransport>();
}

} // namespace aw::smlq_sfw::infra::llm
