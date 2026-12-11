/** @file test_traces.cpp the two inspection commands over a seeded scratch database: the summary, the per-step
    breakdown, an empty answer and a missing database */

#include "app/traces.hpp"

#include "app/runtime.hpp"

#include "core/config/config.hpp"
#include "core/trace_id.hpp"
#include "core/types.hpp"
#include "storage/turn_trace_store.hpp"

#include "test_env.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace app = aw::smlq_sfw::app;
namespace core = aw::smlq_sfw::core;
namespace storage = aw::smlq_sfw::infra::storage;

namespace {

core::TurnStep step(core::TraceId trace, core::TurnStepKind kind, core::TurnStepStatus status, std::int32_t tokens_in,
                    std::int32_t tokens_out, std::int64_t latency_ms, std::vector<std::string> tools = {}) {
    core::TurnStep value;
    value.trace_id = std::move(trace);
    value.kind = kind;
    value.status = status;
    value.tokens_in = tokens_in;
    value.tokens_out = tokens_out;
    value.latency_ms = latency_ms;
    value.tool_calls = std::move(tools);
    return value;
}

core::Config config_for(std::string path) {
    core::Config config;
    config.storage.path = std::move(path);
    return config;
}

} // namespace

TEST_CASE("app: --traces prints the aggregate and the per-step breakdown", "[app][trace][E2E-CLI-10]") {
    smlq_test::ScratchDatabase scratch{"traces"};
    const auto writer = storage::create_turn_trace_writer(scratch.path(), std::make_shared<core::ITelemetry>());
    REQUIRE(writer.has_value());
    const auto trace = core::SequentialTraceIdSource::for_index(1);
    (*writer)->record(step(trace, core::TurnStepKind::model_turn, core::TurnStepStatus::ok, 10, 2, 5));
    (*writer)->record(step(trace, core::TurnStepKind::facts_extract, core::TurnStepStatus::timeout, 0, 0, 7));
    (*writer)->stop();

    const auto config = config_for(scratch.path());
    smlq_test::CaptureStdout capture;
    REQUIRE(app::print_traces(config, 10) == app::kExitOk);
    const auto out = capture.str();
    REQUIRE(out.contains(trace));
    REQUIRE(out.contains("steps=2"));
    REQUIRE(out.contains("tokens=10/2"));
    REQUIRE(out.contains("ms=12"));
    REQUIRE(out.contains("model_turn"));
    REQUIRE(out.contains("facts_extract"));
    REQUIRE(out.contains("timeout"));
    REQUIRE(out.contains("errors=1"));
}

TEST_CASE("app: --trace prints one turn and answers an unknown id with a line", "[app][trace][E2E-CLI-11]") {
    smlq_test::ScratchDatabase scratch{"trace-one"};
    const auto writer = storage::create_turn_trace_writer(scratch.path(), std::make_shared<core::ITelemetry>());
    REQUIRE(writer.has_value());
    const auto trace = core::SequentialTraceIdSource::for_index(2);
    (*writer)->record(step(trace, core::TurnStepKind::tool_exec, core::TurnStepStatus::ok, 0, 0, 3, {"take_photo"}));
    (*writer)->stop();
    const auto config = config_for(scratch.path());

    {
        /* One capture at a time: CaptureStream's contract is not reentrant, and on Win32 a nested capture leaves
           stdout pointing at the first capture's file, so its removal fails and the destructor throws. */
        smlq_test::CaptureStdout capture;
        REQUIRE(app::print_trace(config, trace) == app::kExitOk);
        REQUIRE(capture.str().contains("tools=take_photo"));
    }

    smlq_test::CaptureStdout unknown;
    REQUIRE(app::print_trace(config, core::SequentialTraceIdSource::for_index(9)) == app::kExitOk);
    REQUIRE(unknown.str().contains("no steps for trace"));
}

TEST_CASE("app: --traces on a database that is not there is a start-up failure", "[app][trace]") {
    const auto config = config_for((std::filesystem::temp_directory_path() / "smlq_missing_traces.sqlite3").string());
    REQUIRE(app::print_traces(config, 10) == app::kExitFatal);
}
