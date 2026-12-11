/** @file llm_client_test.cpp ILLMClient's own streamed default: a client that cannot stream answers the buffered
    reply as one delta, through the same `generate` and under the same failure */

#include "core/llm/illm_client.hpp"
#include "core/trace_id.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>

#include <catch2/catch_test_macros.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace cllm = aw::smlq_sfw::core::llm;
namespace core = aw::smlq_sfw::core;

namespace {

struct Buffered final : cllm::ILLMClient {
    cllm::GenerateResponse answer{
        .reply = "whole", .tool_calls = {}, .text = {}, .prompt_tokens = 1, .completion_tokens = 2};
    std::optional<core::ErrorCode> fail_with;
    int generates = 0;

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<cllm::GenerateResponse, core::Error>>
    generate(cllm::GenerateRequest request, aw::tpl::threading::CancellationToken) override {
        ++generates;
        if (fail_with) co_return std::unexpected(core::Error{*fail_with, "scripted", request.trace_id});
        co_return answer;
    }

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<cllm::EmbeddingResponse, core::Error>>
    embed(cllm::EmbeddingRequest) override {
        co_return cllm::EmbeddingResponse{.model = "scripted-embed", .vector = {1.0F}};
    }
};

} // namespace

TEST_CASE("core: a client that cannot stream answers the buffered reply as one delta", "[core][llm]") {
    Buffered inner;
    cllm::GenerateRequest request;
    request.trace_id = core::SequentialTraceIdSource::for_index(3);
    std::vector<std::string> deltas;
    const auto result = inner
                            .generate_streaming(std::move(request), {},
                                                [&deltas](std::string_view piece) { deltas.emplace_back(piece); })
                            .result();
    REQUIRE(result);
    CHECK(*result == "whole");
    CHECK(deltas == std::vector<std::string>{"whole"});
    CHECK(inner.generates == 1);
}

TEST_CASE("core: a streamed turn with no text, or a failed one, is the failure the buffered call answers",
          "[core][llm]") {
    Buffered inner;
    cllm::GenerateRequest request;
    request.trace_id = core::SequentialTraceIdSource::for_index(4);
    std::vector<std::string> deltas;
    const auto stream = [&] {
        return inner.generate_streaming(request, {}, [&deltas](std::string_view piece) { deltas.emplace_back(piece); })
            .result();
    };
    SECTION("a turn that asked for work wrote no reply to stream") {
        inner.answer.reply = "";
        inner.answer.tool_calls.push_back(core::ToolCall{"c1", "look", "{}"});
        const auto result = stream();
        REQUIRE(!result);
        CHECK(result.error().code == core::ErrorCode::llm_invalid_response);
        CHECK(result.error().trace_id == request.trace_id);
    }
    SECTION("a failed generation is its own code and trace") {
        inner.fail_with = core::ErrorCode::llm_timeout;
        const auto result = stream();
        REQUIRE(!result);
        CHECK(result.error().code == core::ErrorCode::llm_timeout);
        CHECK(result.error().trace_id == request.trace_id);
    }
    CHECK(deltas.empty());
}
