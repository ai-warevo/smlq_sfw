/** @file 003_facts.hpp Facts' step: one row per (chat, key), with a confidence and its provenance */

#ifndef STORAGE_MIGRATIONS_003_FACTS_HPP
#define STORAGE_MIGRATIONS_003_FACTS_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* `UNIQUE(chat_id, key)` is the upsert's identity: a fact is one row, so a new value replaces the old instead of
   growing a second, and a key alone never identifies a row across chats. `confidence` is bounded by the schema as well
   as by the store, so a hand-written row is never out of range either. */
inline constexpr Migration kFacts{
    .name = "facts",
    .up = R"sql(
CREATE TABLE facts (
  id INTEGER PRIMARY KEY,
  chat_id INTEGER NOT NULL,
  key TEXT NOT NULL,
  value TEXT NOT NULL,
  confidence REAL NOT NULL CHECK(confidence >= 0 AND confidence <= 1),
  source_message_id INTEGER,
  updated_at TEXT NOT NULL,
  UNIQUE(chat_id, key)
);
)sql",
    .down = R"sql(
DROP TABLE facts;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_003_FACTS_HPP
