/** @file http_fake.hpp ScriptedTransport and RecordingTelemetry — the two collaborators the speech tests script */

#ifndef INFRA_SPEECH_TESTS_HTTP_FAKE_HPP
#define INFRA_SPEECH_TESTS_HTTP_FAKE_HPP

/* Test support for infra/speech. The transport is scripted: every call pops the next answer, so a retry sequence is a
   list and not a timer, and it keeps what it was handed — the URL, the media type and the body — so the multipart request
   can be read back. infra/llm's tests keep a copy of their own: a module's tests/ is not another module's include path,
   and the two fakes record different fields. */

#include "core/trace_id.hpp"
#include "http/http_transport.hpp"

#include <atomic>
#include <chrono>
#include <deque>
#include <expected>
#include <string>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::infra::speech::testing {

class ScriptedTransport final : public http::IHttpTransport {
public:
    std::deque<std::expected<http::HttpResponse, core::Error>> replies;
    std::vector<std::string> urls;
    std::vector<std::string> content_types;
    std::vector<std::string> bodies;
    std::vector<std::chrono::milliseconds> total_timeouts;
    std::atomic<int> calls{0};

    std::expected<http::HttpResponse, core::Error> post(http::HttpRequest request) override {
        ++calls;
        urls.push_back(std::move(request.url));
        content_types.push_back(std::move(request.content_type));
        bodies.push_back(std::move(request.body));
        total_timeouts.push_back(request.total_timeout);
        auto reply = std::move(replies.front());
        replies.pop_front();
        return reply;
    }
};

} // namespace aw::smlq_sfw::infra::speech::testing

#endif // INFRA_SPEECH_TESTS_HTTP_FAKE_HPP
