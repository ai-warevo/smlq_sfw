/** @file 008_turn_traces.hpp Tracing's step: one metadata-only row per turn step, the debug journal of a turn */

#ifndef STORAGE_MIGRATIONS_008_TURN_TRACES_HPP
#define STORAGE_MIGRATIONS_008_TURN_TRACES_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* One row per step, keyed by its trace and its position in it. There is no column for message text, a reply, a prompt,
   a tool argument or a tool result on purpose: the journal is metadata, and a field that cannot hold content cannot
   leak it. `step_index` is assigned by the writer from the trace's current maximum, so the producer keeps no counter
   and a step added by another producer of the same turn still shares the one sequence. `created_at` is the store's own
   UTC clock in the fixed-width text form every date here uses; the retention scan orders by it. */
inline constexpr Migration kTurnTraces{
    .name = "turn_traces",
    .up = R"sql(
CREATE TABLE turn_traces (
  trace_id TEXT NOT NULL,
  step_index INTEGER NOT NULL,
  node_name TEXT NOT NULL,
  tokens_in INTEGER NOT NULL,
  tokens_out INTEGER NOT NULL,
  latency_ms INTEGER NOT NULL,
  tool_calls TEXT NOT NULL DEFAULT '',
  status TEXT NOT NULL,
  created_at TEXT NOT NULL,
  PRIMARY KEY (trace_id, step_index)
);
CREATE INDEX turn_traces_created_at ON turn_traces (created_at);
)sql",
    .down = R"sql(
DROP INDEX turn_traces_created_at;
DROP TABLE turn_traces;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_008_TURN_TRACES_HPP
