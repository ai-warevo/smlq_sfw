/** @file transport_fake.hpp ScriptedTransport — the IHttpTransport both LLM test files drive */

#ifndef INFRA_LLM_TESTS_TRANSPORT_FAKE_HPP
#define INFRA_LLM_TESTS_TRANSPORT_FAKE_HPP

/* The transport, scripted: every call pops the next reply, so a retry sequence is a list and not a timer. Shared by
   the completion and embedding tests; the client is the only thing either of them exercises. */

#include "llm/http_transport.hpp"

#include <atomic>
#include <chrono>
#include <deque>
#include <expected>
#include <string>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::infra::llm::testing {

class ScriptedTransport final : public IHttpTransport {
public:
    std::deque<std::expected<HttpResponse, core::Error>> replies;
    std::vector<std::string> urls;
    std::vector<std::string> bodies;
    std::vector<std::chrono::milliseconds> timeouts;
    std::atomic<int> calls{0};

    std::expected<HttpResponse, core::Error> post(std::string url, std::string body, std::chrono::milliseconds,
                                                  std::chrono::milliseconds total_timeout, core::TraceId) override {
        ++calls;
        urls.push_back(std::move(url));
        bodies.push_back(std::move(body));
        timeouts.push_back(total_timeout);
        auto reply = std::move(replies.front());
        replies.pop_front();
        return reply;
    }
};

} // namespace aw::smlq_sfw::infra::llm::testing

#endif // INFRA_LLM_TESTS_TRANSPORT_FAKE_HPP
