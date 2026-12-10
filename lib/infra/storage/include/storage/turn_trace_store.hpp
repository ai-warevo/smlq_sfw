/** @file turn_trace_store.hpp create_turn_trace_writer, the two trace readers and the retention prune — the debug
    journal's SQLite side */

#ifndef STORAGE_TURN_TRACE_STORE_HPP
#define STORAGE_TURN_TRACE_STORE_HPP

/* The journal is written asynchronously: `record` enqueues and returns, one worker owns the connection, and the turn
   never waits on SQLite. The readers are for the operator's CLI and the nightly prune; each opens its own connection,
   so a `--traces` run or a cleanup never contends with the writer's queue. */

#include "core/error.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/trace/turn_trace.hpp"
#include "core/types.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::infra::storage {

/* One turn as the CLI prints it: its counts, the names of the tools its steps called and the window its rows span. */
struct TurnTraceSummary {
    core::TraceId trace_id;
    std::size_t steps = 0;
    /* Steps whose status was not `ok`: an error, a timeout or the reply's fallback. */
    std::size_t errors = 0;
    std::int64_t tokens_in = 0;
    std::int64_t tokens_out = 0;
    std::int64_t latency_ms = 0;
    std::vector<std::string> tools;
    std::string first_at;
    std::string last_at;
};

/* One step as it is read back, the stored form of `core::TurnStep` plus the index and the store's timestamp. */
struct TurnTraceRow {
    std::uint32_t step_index = 0;
    core::TurnStepKind kind = core::TurnStepKind::model_turn;
    core::TurnStepStatus status = core::TurnStepStatus::ok;
    std::int32_t tokens_in = 0;
    std::int32_t tokens_out = 0;
    std::int64_t latency_ms = 0;
    std::vector<std::string> tool_calls;
    std::string created_at;
};

/* Opens (creating and migrating) the database file and returns the asynchronous writer over its own connection. A
   failure is the connection's own — `storage_unavailable` or `memory_schema_error` — logged here. */
[[nodiscard]] std::expected<std::shared_ptr<core::ITurnTraceWriter>, core::Error>
create_turn_trace_writer(std::string_view db_path, std::shared_ptr<core::ITelemetry> telemetry);

/* The newest `limit` turns, newest first, each already aggregated. A limit of zero answers nothing rather than
   everything: the CLI's bound is a bound, and "all rows" is what retention is for. */
[[nodiscard]] std::expected<std::vector<TurnTraceSummary>, core::Error>
read_turn_traces(std::string_view db_path, std::size_t limit, core::ITelemetry& telemetry);

/* One turn's steps in `step_index` order. An unknown trace is an empty answer, not an error. */
[[nodiscard]] std::expected<std::vector<TurnTraceRow>, core::Error>
read_turn_trace_steps(std::string_view db_path, const core::TraceId& trace_id, core::ITelemetry& telemetry);

/* Deletes every trace row older than `cutoff` and answers how many rows went. The nightly cleanup's only trace call;
   a failure is logged here and reported to the caller, which logs and continues. */
[[nodiscard]] std::expected<std::size_t, core::Error>
prune_turn_traces(std::string_view db_path, core::Timestamp cutoff, core::ITelemetry& telemetry);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_TURN_TRACE_STORE_HPP
