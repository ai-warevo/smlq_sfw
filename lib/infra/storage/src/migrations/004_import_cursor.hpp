/** @file 004_import_cursor.hpp History import's step: the one row per imported export, so a rerun resumes */

#ifndef STORAGE_MIGRATIONS_004_IMPORT_CURSOR_HPP
#define STORAGE_MIGRATIONS_004_IMPORT_CURSOR_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* `source` is the export file the operator named and the row's identity, so one file has one cursor; `file_hash` is
   what recognises the same content under another name, and `last_record_key` the last export entry whose batch
   committed — NULL until the first one does, which is exactly an import that started and stored nothing. */
inline constexpr Migration kImportCursor{
    .name = "import_cursor",
    .up = R"sql(
CREATE TABLE import_cursor (
  source TEXT PRIMARY KEY,
  file_hash TEXT NOT NULL,
  last_record_key TEXT,
  updated_at TEXT NOT NULL
);
)sql",
    .down = R"sql(
DROP TABLE import_cursor;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_004_IMPORT_CURSOR_HPP
