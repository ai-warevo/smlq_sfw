/** @file sqlite_deferred_turn_store.cpp The IDeferredTurnStore over SQLite: the dedupe insert, the due read, the batch
    delete and the pending count, and the factory that opens the file's one connection */

/* Every statement runs under one mutex on the calling coroutine's thread: a local file's write is microseconds, and a
   busy database is bounded by the factory's 5 s busy timeout. */
/* ponytail: a busy wait blocks a pool thread — a storage thread if it ever starves the pool. */

#include "sqlite_deferred_turn_store.hpp"

#include "database.hpp"
#include "sqlite_statement.hpp"
#include "storage_time.hpp"

#include "storage/deferred_turn_store.hpp"

#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <sqlite3.h>

#include <cstddef>
#include <expected>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::infra::storage {

namespace {

/* The row is the message, so a redelivery is the row it already has: `due_at` included, which is what keeps one
   message from being scheduled twice. */
constexpr const char* kInsert =
    "INSERT INTO deferred_turns (chat_id, message_id, sender_user_id, trace_id, text, received_at, due_at, created_at) "
    "VALUES (?, ?, ?, ?, ?, ?, ?, ?) ON CONFLICT(chat_id, message_id) DO NOTHING";
/* The due read: due_at is TEXT in the fixed-width form, so a comparison with the bound text is the chronological one.
   The order is the grouping the tick wants — per chat, oldest message first. */
constexpr const char* kSelectDue =
    "SELECT chat_id, message_id, sender_user_id, trace_id, text, received_at, due_at, created_at FROM deferred_turns "
    "WHERE due_at <= ? ORDER BY chat_id, received_at, message_id";
constexpr const char* kDeleteRow = "DELETE FROM deferred_turns WHERE chat_id = ? AND message_id = ?";
constexpr const char* kSelectPending = "SELECT COUNT(*) FROM deferred_turns";

} // namespace

SqliteDeferredTurnStore::SqliteDeferredTurnStore(sqlite3* db, std::shared_ptr<core::ITelemetry> telemetry)
    : db_(db),
      telemetry_(std::move(telemetry)) {}

SqliteDeferredTurnStore::~SqliteDeferredTurnStore() {
    if (db_ != nullptr) sqlite3_close(db_);
}

aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>
SqliteDeferredTurnStore::save(core::TraceId trace_id, core::DeferredTurn turn) {
    co_return save_now(trace_id, turn);
}

aw::tpl::threading::tasks::Task<std::expected<std::vector<core::DeferredTurn>, core::Error>>
SqliteDeferredTurnStore::due(core::TraceId trace_id, core::Timestamp now) {
    co_return due_now(trace_id, now);
}

aw::tpl::threading::tasks::Task<std::expected<std::size_t, core::Error>>
SqliteDeferredTurnStore::remove(core::TraceId trace_id, std::vector<core::DeferredTurn> rows) {
    co_return remove_now(trace_id, rows);
}

aw::tpl::threading::tasks::Task<std::expected<std::size_t, core::Error>>
SqliteDeferredTurnStore::pending(core::TraceId trace_id) {
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kSelectPending);
    if (stmt.rc() != SQLITE_OK) co_return std::unexpected(failure(stmt.rc(), "pending", trace_id));
    const int rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_ROW) co_return std::unexpected(failure(rc, "pending", trace_id));
    co_return static_cast<std::size_t>(sqlite3_column_int64(stmt.get(), 0));
}

std::expected<void, core::Error> SqliteDeferredTurnStore::save_now(const core::TraceId& trace_id,
                                                                   const core::DeferredTurn& turn) {
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kInsert);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "deferred save", trace_id));
    int rc = bind_i64(stmt.get(), 1, turn.chat_id);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 2, turn.message_id);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 3, turn.sender_user_id);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 4, turn.trace_id);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 5, turn.text);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 6, format_timestamp(turn.received_at));
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 7, format_timestamp(turn.due_at));
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 8, format_timestamp(turn.created_at));
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "deferred save", trace_id));
    rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) return std::unexpected(failure(rc, "deferred save", trace_id));
    return {};
}

std::expected<std::vector<core::DeferredTurn>, core::Error>
SqliteDeferredTurnStore::due_now(const core::TraceId& trace_id, core::Timestamp now) {
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kSelectDue);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "deferred due", trace_id));
    if (const int rc = bind_text(stmt.get(), 1, format_timestamp(now)); rc != SQLITE_OK) {
        return std::unexpected(failure(rc, "deferred due", trace_id));
    }
    std::vector<core::DeferredTurn> rows;
    int rc = SQLITE_ROW;
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        core::DeferredTurn row;
        row.chat_id = sqlite3_column_int64(stmt.get(), 0);
        row.message_id = sqlite3_column_int64(stmt.get(), 1);
        row.sender_user_id = sqlite3_column_int64(stmt.get(), 2);
        row.trace_id = column_text(stmt.get(), 3);
        row.text = column_text(stmt.get(), 4);
        const auto received = parse_timestamp(column_text(stmt.get(), 5));
        const auto due = parse_timestamp(column_text(stmt.get(), 6));
        const auto created = parse_timestamp(column_text(stmt.get(), 7));
        if (!received || !due || !created) {
            return std::unexpected(
                malformed("deferred due: a stored timestamp is not the store's ISO-8601 form", trace_id));
        }
        row.received_at = *received;
        row.due_at = *due;
        row.created_at = *created;
        rows.push_back(std::move(row));
    }
    if (rc != SQLITE_DONE) return std::unexpected(failure(rc, "deferred due", trace_id));
    return rows;
}

/* One transaction for the whole batch: a tick publishes a chat's turn only after its rows are gone, so a partial
   delete would decide the publish on a queue that did not move. */
std::expected<std::size_t, core::Error>
SqliteDeferredTurnStore::remove_now(const core::TraceId& trace_id, const std::vector<core::DeferredTurn>& rows) {
    if (rows.empty()) return std::size_t{0};
    std::scoped_lock lock(mutex_);
    if (auto began = exec("BEGIN IMMEDIATE", "deferred remove", trace_id); !began)
        return std::unexpected(began.error());
    std::size_t removed = 0;
    for (const auto& row : rows) {
        Statement stmt(db_, kDeleteRow);
        int rc = stmt.rc();
        if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 1, row.chat_id);
        if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 2, row.message_id);
        if (rc == SQLITE_OK) rc = sqlite3_step(stmt.get());
        if (rc != SQLITE_DONE) {
            std::ignore = exec("ROLLBACK", "deferred remove", trace_id);
            return std::unexpected(failure(rc, "deferred remove", trace_id));
        }
        removed += static_cast<std::size_t>(sqlite3_changes(db_));
    }
    if (auto committed = exec("COMMIT", "deferred remove", trace_id); !committed) {
        std::ignore = exec("ROLLBACK", "deferred remove", trace_id);
        return std::unexpected(committed.error());
    }
    return removed;
}

std::expected<void, core::Error> SqliteDeferredTurnStore::exec(std::string_view sql, std::string_view what,
                                                               const core::TraceId& trace_id) {
    char* message = nullptr;
    const int rc = sqlite3_exec(db_, std::string{sql}.c_str(), nullptr, nullptr, &message);
    if (rc == SQLITE_OK) return {};
    const std::string text = message != nullptr ? message : sqlite3_errmsg(db_);
    sqlite3_free(message);
    const core::Error error{core::ErrorCode::deferred_turn_store_failed,
                            fmt::format("{}: {} (sqlite {})", what, text, rc), trace_id};
    tel::Error("storage: {} trace_id={} code={} ({})", error.message, trace_id, static_cast<int>(error.code),
               error.code_name());
    telemetry_->sqlite_error(core::SqliteErrorKind::query);
    return std::unexpected(error);
}

core::Error SqliteDeferredTurnStore::failure(int rc, std::string_view what, const core::TraceId& trace_id) {
    const core::Error error{core::ErrorCode::deferred_turn_store_failed,
                            fmt::format("{}: {} (sqlite {})", what, sqlite3_errmsg(db_), rc), trace_id};
    tel::Error("storage: {} trace_id={} code={} ({})", error.message, trace_id, static_cast<int>(error.code),
               error.code_name());
    telemetry_->sqlite_error(core::SqliteErrorKind::query);
    return error;
}

core::Error SqliteDeferredTurnStore::malformed(std::string message, const core::TraceId& trace_id) {
    const core::Error error{core::ErrorCode::memory_schema_error, std::move(message), trace_id};
    tel::Error("storage: {} trace_id={} code={} ({})", error.message, trace_id, static_cast<int>(error.code),
               error.code_name());
    telemetry_->sqlite_error(core::SqliteErrorKind::schema);
    return error;
}

std::expected<std::shared_ptr<core::IDeferredTurnStore>, core::Error>
create_deferred_turn_store(std::string_view db_path, std::shared_ptr<core::ITelemetry> telemetry) {
    auto db = open_database(db_path, *telemetry);
    if (!db) return std::unexpected(std::move(db.error()));
    return std::shared_ptr<core::IDeferredTurnStore>(new SqliteDeferredTurnStore(*db, std::move(telemetry)));
}

} // namespace aw::smlq_sfw::infra::storage
