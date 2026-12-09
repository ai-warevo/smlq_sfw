/** @file 002_embeddings.hpp Recall's step: one float32 vector per stored message, cascaded with its row */

#ifndef STORAGE_MIGRATIONS_002_EMBEDDINGS_HPP
#define STORAGE_MIGRATIONS_002_EMBEDDINGS_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* `model` and `dimension` label the vector, so a query only compares vectors of its own kind. The cascade is what keeps
   retention honest: deleting a message deletes its vector in the same statement. */
inline constexpr Migration kEmbeddings{
    .name = "embeddings",
    .up = R"sql(
CREATE TABLE embeddings (
  message_row_id INTEGER PRIMARY KEY REFERENCES conversation_messages(id) ON DELETE CASCADE,
  model TEXT NOT NULL,
  dimension INTEGER NOT NULL CHECK(dimension > 0),
  vector BLOB NOT NULL,
  created_at TEXT NOT NULL
);
)sql",
    .down = R"sql(
DROP TABLE embeddings;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_002_EMBEDDINGS_HPP
