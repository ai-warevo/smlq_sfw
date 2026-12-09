/** @file migrations.cpp The schema statements and the user_version runner */

#include "migrations.hpp"

#include <fmt/core.h>

#include <array>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::infra::storage {

namespace {

/* The one table of the conversation. `created_at` is the message's own date as storage_time writes it, the ordering
   and retention key; `source` is 'live' for this phase, 'imported' once History import exists. The unique key is what
   makes a redelivered message idempotent. */
constexpr std::string_view kConversationMessages = R"sql(
CREATE TABLE conversation_messages (
  id INTEGER PRIMARY KEY,
  chat_id INTEGER NOT NULL,
  message_id INTEGER NOT NULL,
  sender_user_id INTEGER NOT NULL,
  direction TEXT NOT NULL CHECK (direction IN ('in','out')),
  text TEXT NOT NULL,
  created_at TEXT NOT NULL,
  source TEXT NOT NULL DEFAULT 'live',
  UNIQUE(chat_id, message_id)
);
CREATE INDEX conversation_messages_chat_time
  ON conversation_messages(chat_id, created_at DESC);
)sql";

/* Recall's table: one float32 vector per stored message, labelled with the model that produced it and its dimension,
   so a query only compares vectors of its own kind. The cascade is what keeps retention honest: deleting a message
   deletes its vector in the same statement. */
constexpr std::string_view kEmbeddings = R"sql(
CREATE TABLE embeddings (
  message_row_id INTEGER PRIMARY KEY REFERENCES conversation_messages(id) ON DELETE CASCADE,
  model TEXT NOT NULL,
  dimension INTEGER NOT NULL CHECK(dimension > 0),
  vector BLOB NOT NULL,
  created_at TEXT NOT NULL
);
)sql";

constexpr std::array<std::string_view, 2> kMigrations{kConversationMessages, kEmbeddings};

/* Runs one statement and reports SQLite's own message on failure. */
std::string exec(sqlite3* db, std::string_view sql, int& rc) {
    char* message = nullptr;
    rc = sqlite3_exec(db, std::string{sql}.c_str(), nullptr, nullptr, &message);
    if (rc == SQLITE_OK) return {};
    std::string text = message != nullptr ? message : sqlite3_errmsg(db);
    sqlite3_free(message);
    return text;
}

std::expected<int, core::Error> user_version(sqlite3* db) {
    sqlite3_stmt* raw = nullptr;
    if (sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &raw, nullptr) != SQLITE_OK) {
        return std::unexpected(core::Error{core::ErrorCode::memory_schema_error,
                                           fmt::format("cannot read user_version: {}", sqlite3_errmsg(db))});
    }
    int version = 0;
    if (sqlite3_step(raw) == SQLITE_ROW) version = sqlite3_column_int(raw, 0);
    sqlite3_finalize(raw);
    return version;
}

} // namespace

std::span<const std::string_view> migrations() {
    return kMigrations;
}

std::expected<void, core::Error> migrate(sqlite3* db) {
    const auto current = user_version(db);
    if (!current) return std::unexpected(current.error());
    if (static_cast<std::size_t>(*current) > kMigrations.size()) {
        return std::unexpected(
            core::Error{core::ErrorCode::memory_schema_error,
                        fmt::format("database user_version={} is newer than this build's {} — refusing to write",
                                    *current, kMigrations.size())});
    }
    for (auto index = static_cast<std::size_t>(*current); index < kMigrations.size(); ++index) {
        const auto next = index + 1;
        int rc = SQLITE_OK;
        if (auto message = exec(db, "BEGIN IMMEDIATE", rc); rc != SQLITE_OK) {
            return std::unexpected(core::Error{core::ErrorCode::memory_schema_error,
                                               fmt::format("migration {} could not begin: {}", next, message)});
        }
        if (auto message = exec(db, kMigrations.at(index), rc); rc != SQLITE_OK) {
            (void)exec(db, "ROLLBACK", rc);
            return std::unexpected(core::Error{core::ErrorCode::memory_schema_error,
                                               fmt::format("migration {} failed: {}", next, message)});
        }
        if (auto message = exec(db, fmt::format("PRAGMA user_version = {}", next), rc); rc != SQLITE_OK) {
            (void)exec(db, "ROLLBACK", rc);
            return std::unexpected(
                core::Error{core::ErrorCode::memory_schema_error,
                            fmt::format("migration {} could not record its version: {}", next, message)});
        }
        if (auto message = exec(db, "COMMIT", rc); rc != SQLITE_OK) {
            return std::unexpected(core::Error{core::ErrorCode::memory_schema_error,
                                               fmt::format("migration {} could not commit: {}", next, message)});
        }
    }
    return {};
}

} // namespace aw::smlq_sfw::infra::storage
