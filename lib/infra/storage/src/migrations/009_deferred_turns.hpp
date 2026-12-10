/** @file 009_deferred_turns.hpp Presence's step: one row per message that arrived while she slept, and its due time */

#ifndef STORAGE_MIGRATIONS_009_DEFERRED_TURNS_HPP
#define STORAGE_MIGRATIONS_009_DEFERRED_TURNS_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* The sleep gate's queue, one row per message of a sleeping burst, keyed by the message it holds, so a redelivery
   after a restart keeps one row and the answer stays scheduled once. `received_at` is the message's own date (the
   conversation's `created_at` rule) and `due_at` the first instant after the quiet window that swallowed it; the index
   is the due read's scan. `text` and `trace_id` are the message and the turn that deferred it — the queue is the one
   table that holds words outside the conversation, because resuming them needs them when the store's own window is not
   what answers. `created_at` is the gate's clock, so a reader can tell a fresh row from one a restart left behind. */
inline constexpr Migration kDeferredTurns{
    .name = "deferred_turns",
    .up = R"sql(
CREATE TABLE deferred_turns (
  chat_id INTEGER NOT NULL,
  message_id INTEGER NOT NULL,
  sender_user_id INTEGER NOT NULL,
  trace_id TEXT NOT NULL,
  text TEXT NOT NULL,
  received_at TEXT NOT NULL,
  due_at TEXT NOT NULL,
  created_at TEXT NOT NULL,
  PRIMARY KEY (chat_id, message_id)
);
CREATE INDEX deferred_turns_due_idx ON deferred_turns (due_at);
)sql",
    .down = R"sql(
DROP INDEX deferred_turns_due_idx;
DROP TABLE deferred_turns;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_009_DEFERRED_TURNS_HPP
