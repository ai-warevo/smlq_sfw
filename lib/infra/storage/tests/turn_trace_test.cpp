/** @file turn_trace_test.cpp the journal's round trip, its metadata-only columns, the reader aggregation, the prune and
    the fail-open write */

#include "storage/turn_trace_store.hpp"

#include "core/telemetry/itelemetry.hpp"
#include "core/trace_id.hpp"
#include "core/types.hpp"

#include "testing.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fmt/core.h>
#include <spdlog/spdlog.h>
#include <sqlite3.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace core = aw::smlq_sfw::core;
namespace storage = aw::smlq_sfw::infra::storage;
namespace testing = aw::smlq_sfw::infra::storage::testing;

namespace {

/* A scratch database that removes itself: one directory per case under TMPDIR, so the owner-only directory the
   factory creates is the case's own. */
class ScratchDatabase {
public:
    explicit ScratchDatabase(std::string name = "default")
        : root_(std::filesystem::temp_directory_path() / ("smlq_trace_" + std::move(name))) {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
        std::filesystem::create_directories(root_, error);
        REQUIRE(!error);
    }
    ~ScratchDatabase() {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
    }
    ScratchDatabase(const ScratchDatabase&) = delete;
    ScratchDatabase& operator=(const ScratchDatabase&) = delete;

    [[nodiscard]] std::string path() const { return (root_ / "state.sqlite3").string(); }

private:
    std::filesystem::path root_;
};

core::TurnStep step(std::string_view trace, core::TurnStepKind kind, core::TurnStepStatus status,
                    std::int32_t tokens_in, std::int32_t tokens_out, std::int64_t latency_ms,
                    std::vector<std::string> tools = {}) {
    core::TurnStep value;
    value.trace_id = std::string{trace};
    value.kind = kind;
    value.status = status;
    value.tokens_in = tokens_in;
    value.tokens_out = tokens_out;
    value.latency_ms = latency_ms;
    value.tool_calls = std::move(tools);
    return value;
}

} // namespace

TEST_CASE("storage: a turn trace row carries metadata only", "[storage][trace][RULE-CONTENT-08]") {
    ScratchDatabase scratch{"metadata"};
    const auto writer = storage::create_turn_trace_writer(scratch.path(), std::make_shared<core::ITelemetry>());
    REQUIRE(writer.has_value());
    const auto first = core::SequentialTraceIdSource::for_index(1);
    const auto second = core::SequentialTraceIdSource::for_index(2);
    (*writer)->record(step(first, core::TurnStepKind::model_turn, core::TurnStepStatus::ok, 10, 2, 5));
    (*writer)->record(step(first, core::TurnStepKind::facts_extract, core::TurnStepStatus::timeout, 0, 0, 7));
    (*writer)->record(
        step(second, core::TurnStepKind::tool_exec, core::TurnStepStatus::ok, 0, 0, 3, {"take_photo", "find_tools"}));
    (*writer)->stop();

    /* The schema is the privacy contract: there is no column a message, a prompt, a tool argument or a reply could
       be written to. */
    sqlite3* raw = testing::open_raw(scratch.path());
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(sqlite3_prepare_v2(raw, "PRAGMA table_info(turn_traces)", -1, &stmt, nullptr) == SQLITE_OK);
    std::vector<std::string> columns;
    while (sqlite3_step(stmt) == SQLITE_ROW) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) — SQLite hands text back as unsigned char
        columns.emplace_back(reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1)));
    }
    sqlite3_finalize(stmt);
    sqlite3_close(raw);
    REQUIRE(columns == std::vector<std::string>{"trace_id", "step_index", "node_name", "tokens_in", "tokens_out",
                                                "latency_ms", "tool_calls", "status", "created_at"});

    core::ITelemetry telemetry;
    const auto turns = storage::read_turn_traces(scratch.path(), 10, telemetry);
    REQUIRE(turns.has_value());
    REQUIRE(turns->size() == 2);
    /* The newest trace is the one written last; both are aggregated by their own id. */
    REQUIRE(turns->at(0).trace_id == second);
    REQUIRE(turns->at(0).steps == 1);
    REQUIRE(turns->at(0).tools == std::vector<std::string>{"find_tools", "take_photo"});
    REQUIRE(turns->at(1).trace_id == first);
    REQUIRE(turns->at(1).steps == 2);
    REQUIRE(turns->at(1).errors == 1);
    REQUIRE(turns->at(1).tokens_in == 10);
    REQUIRE(turns->at(1).tokens_out == 2);
    REQUIRE(turns->at(1).latency_ms == 12);
    REQUIRE(turns->at(1).tools.empty());
    REQUIRE(turns->at(1).first_at.size() == 20);
    REQUIRE(turns->at(1).last_at.size() == 20);

    const auto steps = storage::read_turn_trace_steps(scratch.path(), first, telemetry);
    REQUIRE(steps.has_value());
    REQUIRE(steps->size() == 2);
    REQUIRE(steps->at(0).step_index == 1);
    REQUIRE(steps->at(0).kind == core::TurnStepKind::model_turn);
    REQUIRE(steps->at(0).status == core::TurnStepStatus::ok);
    REQUIRE(steps->at(0).tokens_in == 10);
    REQUIRE(steps->at(1).step_index == 2);
    REQUIRE(steps->at(1).kind == core::TurnStepKind::facts_extract);
    REQUIRE(steps->at(1).status == core::TurnStepStatus::timeout);

    /* A limit of zero means nothing, and an unknown trace is an empty answer. */
    REQUIRE(storage::read_turn_traces(scratch.path(), 0, telemetry)->empty());
    REQUIRE(storage::read_turn_trace_steps(scratch.path(), core::SequentialTraceIdSource::for_index(9), telemetry)
                ->empty());
}

TEST_CASE("storage: a failed trace write is one Warn and the turn goes on", "[storage][trace][RULE-CONTENT-08]") {
    testing::LogCapture capture;
    ScratchDatabase scratch{"failure"};
    const auto writer = storage::create_turn_trace_writer(scratch.path(), std::make_shared<core::ITelemetry>());
    REQUIRE(writer.has_value());

    /* Removing the table the writer was built over is the one way to make its next insert fail without a second
       production seam: the worker logs, counts and keeps running. */
    sqlite3* raw = testing::open_raw(scratch.path());
    testing::exec_raw(raw, "DROP TABLE turn_traces");
    sqlite3_close(raw);

    (*writer)->record(step(core::SequentialTraceIdSource::for_index(1), core::TurnStepKind::model_turn,
                           core::TurnStepStatus::ok, 1, 1, 1));
    (*writer)->stop();
    REQUIRE(!capture.line_containing(spdlog::level::warn, "trace: step not recorded").empty());
    /* A record after stop is dropped, not an exception: shutdown may race a step that was already under way. */
    (*writer)->record(step(core::SequentialTraceIdSource::for_index(2), core::TurnStepKind::model_turn,
                           core::TurnStepStatus::ok, 1, 1, 1));
}

TEST_CASE("storage: turn trace retention deletes only rows older than its cutoff", "[storage][trace]") {
    ScratchDatabase scratch{"retention"};
    const auto old_writer = storage::create_turn_trace_writer(scratch.path(), std::make_shared<core::ITelemetry>());
    REQUIRE(old_writer.has_value());
    (*old_writer)
        ->record(step(core::SequentialTraceIdSource::for_index(1), core::TurnStepKind::model_turn,
                      core::TurnStepStatus::ok, 1, 1, 1));
    (*old_writer)->stop();

    /* Backdate the one row; the second turn is written after it and stays. */
    sqlite3* raw = testing::open_raw(scratch.path());
    testing::exec_raw(raw, "UPDATE turn_traces SET created_at = '2020-01-01T00:00:00Z'");
    sqlite3_close(raw);

    const auto fresh_writer = storage::create_turn_trace_writer(scratch.path(), std::make_shared<core::ITelemetry>());
    REQUIRE(fresh_writer.has_value());
    (*fresh_writer)
        ->record(step(core::SequentialTraceIdSource::for_index(2), core::TurnStepKind::model_turn,
                      core::TurnStepStatus::ok, 2, 2, 2));
    (*fresh_writer)->stop();

    core::ITelemetry telemetry;
    const auto cutoff = core::Timestamp{std::chrono::seconds{1609459200}}; /* 2021-01-01T00:00:00Z */
    const auto removed = storage::prune_turn_traces(scratch.path(), cutoff, telemetry);
    REQUIRE(removed.has_value());
    REQUIRE(*removed == 1);
    const auto turns = storage::read_turn_traces(scratch.path(), 10, telemetry);
    REQUIRE(turns.has_value());
    REQUIRE(turns->size() == 1);
    REQUIRE(turns->at(0).trace_id == core::SequentialTraceIdSource::for_index(2));
}
