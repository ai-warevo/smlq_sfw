/** @file migrator.hpp The ordered migration list and the user_version runner, forward and back */

#ifndef STORAGE_MIGRATOR_HPP
#define STORAGE_MIGRATOR_HPP

#include "core/error.hpp"

#include <sqlite3.h>

#include <expected>

namespace aw::smlq_sfw::infra::storage {

/* The `user_version` a fully migrated file carries: the number of migration files this build knows. */
[[nodiscard]] int schema_version();

/* Applies the migration files the database has not run yet, each inside its own transaction, and moves
   `PRAGMA user_version` with each. A version past this build's list is `memory_schema_error`: the file belongs to a
   newer binary. The caller owns the connection and logs the failure. */
[[nodiscard]] std::expected<void, core::Error> migrate(sqlite3* db);

/* Rolls the file back to `target` by running the `down` statements of every later migration, newest first, each in its
   own transaction. The bot never calls this at start: it is the restore drill and the test that keeps every `down` the
   exact inverse of its `up`. */
[[nodiscard]] std::expected<void, core::Error> rollback_to(sqlite3* db, int target);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_MIGRATOR_HPP
