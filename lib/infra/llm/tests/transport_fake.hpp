/** @file transport_fake.hpp ScriptedTransport — the IHttpTransport both LLM test files drive */

#ifndef INFRA_LLM_TESTS_TRANSPORT_FAKE_HPP
#define INFRA_LLM_TESTS_TRANSPORT_FAKE_HPP

/* The transport, scripted: every call pops the next reply, so a retry sequence is a list and not a timer. Shared by
   the completion and embedding tests; the client is the only thing either of them exercises. */

#include "http/http_transport.hpp"

#include <atomic>
#include <chrono>
#include <deque>
#include <expected>
#include <string>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::infra::llm::testing {

namespace http = aw::smlq_sfw::infra::http;

class ScriptedTransport final : public http::IHttpTransport {
public:
    std::deque<std::expected<http::HttpResponse, core::Error>> replies;
    std::vector<std::string> urls;
    std::vector<std::string> bodies;
    std::vector<std::chrono::milliseconds> timeouts;
    std::atomic<int> calls{0};

    std::expected<http::HttpResponse, core::Error> post(http::HttpRequest request) override {
        ++calls;
        urls.push_back(std::move(request.url));
        bodies.push_back(std::move(request.body));
        timeouts.push_back(request.total_timeout);
        auto reply = std::move(replies.front());
        replies.pop_front();
        return reply;
    }
};

} // namespace aw::smlq_sfw::infra::llm::testing

#endif // INFRA_LLM_TESTS_TRANSPORT_FAKE_HPP
