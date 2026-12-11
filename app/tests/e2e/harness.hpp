/** @file harness.hpp The shared e2e test support: catalog ids, the production Telemetry, metric parsing and the model
    that is never called. Test support, never public. */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef APP_TESTS_E2E_HARNESS_HPP
#define APP_TESTS_E2E_HARNESS_HPP

#include "core/config.hpp"
#include "core/error.hpp"
#include "core/llm/illm_client.hpp"
#include "core/types.hpp"

#include "telemetry/metrics.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace e2e {

namespace core = aw::smlq_sfw::core;
namespace cllm = aw::smlq_sfw::core::llm;
namespace tel = aw::smlq_sfw::telemetry;

/* The catalog's shared ids: the husband, one admitted contact, the account itself, and the private chat. */
constexpr std::int64_t kHusband = 1000;
constexpr std::int64_t kContact = 301;
constexpr std::int64_t kSelf = 900;
constexpr std::int64_t kChat = 403;
/* Telegram's own clock for a graph case; the backlog boundary and every message date are this unless a case says not. */
constexpr std::int32_t kServerTime = 1'700'000'000;

inline core::TelegramConfig telegram_config() {
    core::TelegramConfig config;
    config.husband_user_id = kHusband;
    config.tdlib_db_path = "data/e2e-tdlib";
    return config;
}

/* The production registry and its /health state: `render()` is the exact text /metrics serves, so a case asserts the
   same family and label set an operator reads. */
inline std::shared_ptr<tel::Telemetry> make_telemetry() {
    auto created = tel::Telemetry::create("127.0.0.1:0");
    if (!created) throw std::runtime_error("e2e: Telemetry::create failed: " + created.error().message);
    return {std::move(*created)};
}

/* The value of one exposition line, `name{labels}`: the labels string is written exactly as the catalog writes it. */
inline double metric_value(const std::string& exposition, std::string_view name, std::string_view labels = {}) {
    const std::string needle = std::string{name} + std::string{labels};
    std::size_t at = 0;
    while (at < exposition.size()) {
        const auto end = exposition.find('\n', at);
        const std::string_view line{exposition.data() + at, (end == std::string::npos ? exposition.size() : end) - at};
        if (line.starts_with(needle) && line.size() > needle.size() && line.at(needle.size()) == ' ') {
            return std::stod(std::string{line.substr(needle.size() + 1)});
        }
        if (end == std::string::npos) break;
        at = end + 1;
    }
    throw std::runtime_error("e2e: no metric " + needle);
}

/* Polls a predicate until it holds or the bound passes; no case sleeps on a fixed delay. */
template <class Predicate>
bool wait_until(Predicate predicate, std::chrono::milliseconds timeout = std::chrono::seconds{2}) {
    const auto until = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < until) {
        if (predicate()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    return predicate();
}

/* The model a channel-only case needs: a generation is a failed call, but a stored message's embedding is a valid
   one-dimensional vector, so the writer never logs an embedding failure into a channel assertion. */
struct ChannelLlm final : cllm::ILLMClient {
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<cllm::GenerateResponse, core::Error>>
    generate(cllm::GenerateRequest request, aw::tpl::threading::CancellationToken) override {
        co_return std::unexpected(core::Error{core::ErrorCode::llm_unavailable, "e2e: no model", request.trace_id});
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<cllm::EmbeddingResponse, core::Error>>
    embed(cllm::EmbeddingRequest) override {
        co_return cllm::EmbeddingResponse{.model = "e2e-channel", .vector = {1.0F}};
    }
};

} // namespace e2e

#endif // APP_TESTS_E2E_HARNESS_HPP
