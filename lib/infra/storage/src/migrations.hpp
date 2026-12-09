/** @file migrations.hpp The migration list and its runner — one numbered migration per phase */

#ifndef STORAGE_MIGRATIONS_HPP
#define STORAGE_MIGRATIONS_HPP

#include "core/error.hpp"

#include <sqlite3.h>

#include <expected>
#include <span>
#include <string_view>

namespace aw::smlq_sfw::infra::storage {

/* The schema statements, in the order `PRAGMA user_version` counts them. One entry per phase: this phase created
   `conversation_messages`; Recall adds `embeddings`, Facts `facts`, and so on. An entry is appended, never edited:
   a shipped database already ran the earlier ones. */
[[nodiscard]] std::span<const std::string_view> migrations();

/* Applies the migrations the file has not run yet, inside one transaction per migration, and moves
   `PRAGMA user_version` with each. A version past this build's list is `memory_schema_error`: the file belongs to a
   newer binary. The caller owns the connection and logs the failure. */
[[nodiscard]] std::expected<void, core::Error> migrate(sqlite3* db);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_MIGRATIONS_HPP
