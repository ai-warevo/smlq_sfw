/** @file test_tracing.cpp the client decorator: one step per generate, the schema's node, the counts and the statuses,
    and no step for an embedding */

#include "brain/tracing_llm_client.hpp"

#include "core/llm/illm_client.hpp"
#include "core/trace/turn_trace.hpp"
#include "core/trace_id.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cllm = aw::smlq_sfw::core::llm;
namespace core = aw::smlq_sfw::core;
namespace brain = aw::smlq_sfw::brain;

namespace {

/* Collects what the decorator recorded; `record` may run on the test's thread only, but the mutex makes the fixture
   independent of that. */
struct RecordingWriter final : core::ITurnTraceWriter {
    mutable std::mutex mu;
    std::vector<core::TurnStep> steps;
    bool stopped = false;

    void record(core::TurnStep step) override {
        std::scoped_lock lock(mu);
        steps.push_back(std::move(step));
    }
    void stop() override { stopped = true; }
};

/* The model, scripted per case: a fixed answer or a fixed error, and the schema the last request named. */
struct ScriptedLlm final : cllm::ILLMClient {
    std::optional<core::ErrorCode> fail_with;
    cllm::ResponseSchema last_schema = cllm::ResponseSchema::reply;

    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<cllm::GenerateResponse, core::Error>>
    generate(cllm::GenerateRequest request, aw::tpl::threading::CancellationToken) override {
        last_schema = request.response_schema;
        if (fail_with) co_return std::unexpected(core::Error{*fail_with, "scripted failure", request.trace_id});
        co_return cllm::GenerateResponse{
            .reply = "SECRET REPLY TEXT", .tool_calls = {}, .text = {}, .prompt_tokens = 120, .completion_tokens = 7};
    }
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<cllm::EmbeddingResponse, core::Error>>
    embed(cllm::EmbeddingRequest) override {
        co_return cllm::EmbeddingResponse{.model = "scripted-embed", .vector = {1.0F, 0.0F}};
    }
};

/* Two clock reads per generation: start and finish five milliseconds apart. */
struct StepClock {
    mutable std::int64_t calls = 0;
    [[nodiscard]] std::chrono::steady_clock::time_point operator()() const {
        return std::chrono::steady_clock::time_point{} + std::chrono::milliseconds{5 * ++calls};
    }
};

cllm::GenerateRequest request_for(core::TraceId trace, cllm::ResponseSchema schema) {
    cllm::GenerateRequest request;
    request.trace_id = std::move(trace);
    request.response_schema = schema;
    return request;
}

} // namespace

TEST_CASE("brain: a traced generation records its counts and never its text", "[brain][trace][RULE-CONTENT-08]") {
    auto inner = std::make_shared<ScriptedLlm>();
    auto writer = std::make_shared<RecordingWriter>();
    auto traced = brain::trace_llm_client(inner, writer, StepClock{});
    const auto trace = core::SequentialTraceIdSource::for_index(1);

    const auto result =
        traced->generate(request_for(trace, cllm::ResponseSchema::reply), aw::tpl::threading::CancellationToken{})
            .result();
    REQUIRE(result.has_value());
    REQUIRE(writer->steps.size() == 1);
    const auto& step = writer->steps.at(0);
    REQUIRE(step.trace_id == trace);
    REQUIRE(step.kind == core::TurnStepKind::model_turn);
    REQUIRE(step.status == core::TurnStepStatus::ok);
    REQUIRE(step.tokens_in == 120);
    REQUIRE(step.tokens_out == 7);
    REQUIRE(step.latency_ms == 5);
    REQUIRE(step.tool_calls.empty());

    /* An embedding is recall's enrichment, not a turn step. */
    const auto embedding = traced->embed(cllm::EmbeddingRequest{.trace_id = trace, .input = "hello"}).result();
    REQUIRE(embedding.has_value());
    REQUIRE(writer->steps.size() == 1);
}

TEST_CASE("brain: a traced failure carries the schema's status", "[brain][trace]") {
    auto inner = std::make_shared<ScriptedLlm>();
    auto writer = std::make_shared<RecordingWriter>();
    auto traced = brain::trace_llm_client(inner, writer, StepClock{});
    const auto trace = core::SequentialTraceIdSource::for_index(2);

    inner->fail_with = core::ErrorCode::llm_timeout;
    REQUIRE(!traced->generate(request_for(trace, cllm::ResponseSchema::reply), aw::tpl::threading::CancellationToken{})
                 .result()
                 .has_value());
    inner->fail_with = core::ErrorCode::llm_timeout;
    REQUIRE(!traced->generate(request_for(trace, cllm::ResponseSchema::facts), aw::tpl::threading::CancellationToken{})
                 .result()
                 .has_value());
    inner->fail_with = core::ErrorCode::llm_unavailable;
    REQUIRE(!traced->generate(request_for(trace, cllm::ResponseSchema::mood), aw::tpl::threading::CancellationToken{})
                 .result()
                 .has_value());

    REQUIRE(writer->steps.size() == 3);
    REQUIRE(writer->steps.at(0).kind == core::TurnStepKind::model_turn);
    REQUIRE(writer->steps.at(0).status == core::TurnStepStatus::fallback);
    REQUIRE(writer->steps.at(1).kind == core::TurnStepKind::facts_extract);
    REQUIRE(writer->steps.at(1).status == core::TurnStepStatus::timeout);
    REQUIRE(writer->steps.at(2).kind == core::TurnStepKind::mood_proposal);
    REQUIRE(writer->steps.at(2).status == core::TurnStepStatus::error);
    REQUIRE(writer->steps.at(0).tokens_in == 0);
    REQUIRE(writer->steps.at(0).tokens_out == 0);
}
