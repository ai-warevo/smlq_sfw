/** @file sqlite_memory_store.cpp The IMemoryStore over SQLite: insert with dedupe, newest window, retention delete.

    Every statement runs under one mutex on the calling coroutine's thread: a local file's write is microseconds, and
    a busy database is bounded by the factory's 5 s busy timeout. */
/* ponytail: a busy wait blocks a pool thread — a storage thread if it ever starves the pool. */

#include "sqlite_memory_store.hpp"

#include "storage_time.hpp"

#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::infra::storage {

namespace {

constexpr const char* kInsert =
    "INSERT INTO conversation_messages (chat_id, message_id, sender_user_id, direction, text, created_at, source) "
    "VALUES (?, ?, ?, ?, ?, ?, ?) ON CONFLICT(chat_id, message_id) DO NOTHING";
constexpr const char* kSelectRecent =
    "SELECT chat_id, message_id, sender_user_id, direction, text, created_at, source FROM conversation_messages "
    "WHERE chat_id = ? ORDER BY created_at DESC, id DESC LIMIT ?";
constexpr const char* kDeleteOlder = "DELETE FROM conversation_messages WHERE created_at < ?";

/* A prepared statement, finalised by its destructor. `rc()` is prepare's result. */
class Statement {
public:
    Statement(sqlite3* db, const char* sql)
        : rc_(sqlite3_prepare_v2(db, sql, -1, &stmt_, nullptr)) {}
    ~Statement() {
        if (stmt_ != nullptr) sqlite3_finalize(stmt_);
    }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    [[nodiscard]] int rc() const { return rc_; }
    [[nodiscard]] sqlite3_stmt* get() const { return stmt_; }

private:
    sqlite3_stmt* stmt_ = nullptr;
    int rc_ = SQLITE_ERROR;
};

int bind_i64(sqlite3_stmt* stmt, int index, std::int64_t value) {
    return sqlite3_bind_int64(stmt, index, value);
}

/* SQLITE_TRANSIENT: SQLite copies the bytes, so a temporary string is safe to bind. */
int bind_text(sqlite3_stmt* stmt, int index, std::string_view value) {
    return sqlite3_bind_text(stmt, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT);
}

std::string column_text(sqlite3_stmt* stmt, int index) {
    const auto* text = sqlite3_column_text(stmt, index);
    if (text == nullptr) return {};
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) — SQLite hands back the UTF-8 bytes as unsigned char
    return std::string{reinterpret_cast<const char*>(text),
                       static_cast<std::size_t>(sqlite3_column_bytes(stmt, index))};
}

const char* direction_text(core::MessageDirection direction) {
    return direction == core::MessageDirection::outgoing ? "out" : "in";
}

} // namespace

SqliteMemoryStore::SqliteMemoryStore(sqlite3* db, std::shared_ptr<core::ITelemetry> telemetry)
    : db_(db),
      telemetry_(std::move(telemetry)) {}

SqliteMemoryStore::~SqliteMemoryStore() {
    if (db_ != nullptr) sqlite3_close(db_);
}

aw::tpl::threading::tasks::Task<std::expected<void, core::Error>> SqliteMemoryStore::save(core::TraceId trace_id,
                                                                                          core::MemoryMessage message) {
    auto result = save_now(trace_id, message);
    telemetry_->memory_save(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

std::expected<void, core::Error> SqliteMemoryStore::save_now(const core::TraceId& trace_id,
                                                             const core::MemoryMessage& message) {
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kInsert);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "save", trace_id));
    int rc = bind_i64(stmt.get(), 1, message.chat_id);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 2, message.message_id);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 3, message.sender_user_id);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 4, direction_text(message.direction));
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 5, message.text);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 6, format_timestamp(message.created_at));
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 7, message.source);
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "save", trace_id));
    rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) return std::unexpected(failure(rc, "save", trace_id));
    return {};
}

aw::tpl::threading::tasks::Task<std::expected<std::vector<core::MemoryMessage>, core::Error>>
SqliteMemoryStore::recent(core::TraceId trace_id, core::ChatId chat_id, std::size_t limit) {
    auto result = recent_now(trace_id, chat_id, limit);
    telemetry_->memory_read(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

std::expected<std::vector<core::MemoryMessage>, core::Error>
SqliteMemoryStore::recent_now(const core::TraceId& trace_id, core::ChatId chat_id, std::size_t limit) {
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kSelectRecent);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "recent", trace_id));
    int rc = bind_i64(stmt.get(), 1, chat_id);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 2, static_cast<std::int64_t>(limit));
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "recent", trace_id));

    std::vector<core::MemoryMessage> rows;
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        core::MemoryMessage message;
        message.chat_id = sqlite3_column_int64(stmt.get(), 0);
        message.message_id = sqlite3_column_int64(stmt.get(), 1);
        message.sender_user_id = sqlite3_column_int64(stmt.get(), 2);
        message.direction =
            column_text(stmt.get(), 3) == "out" ? core::MessageDirection::outgoing : core::MessageDirection::incoming;
        message.text = column_text(stmt.get(), 4);
        const auto created = parse_timestamp(column_text(stmt.get(), 5));
        if (!created) {
            return std::unexpected(report(core::ErrorCode::memory_schema_error, core::SqliteErrorKind::schema,
                                          "recent: stored created_at is not the store's ISO-8601 form", trace_id));
        }
        message.created_at = *created;
        message.source = column_text(stmt.get(), 6);
        rows.push_back(std::move(message));
    }
    if (rc != SQLITE_DONE) return std::unexpected(failure(rc, "recent", trace_id));
    return rows;
}

aw::tpl::threading::tasks::Task<std::expected<std::size_t, core::Error>>
SqliteMemoryStore::remove_older_than(core::TraceId trace_id, core::Timestamp cutoff) {
    auto result = remove_now(trace_id, cutoff);
    telemetry_->memory_delete(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

std::expected<std::size_t, core::Error> SqliteMemoryStore::remove_now(const core::TraceId& trace_id,
                                                                      core::Timestamp cutoff) {
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kDeleteOlder);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "retention", trace_id));
    const int rc = bind_text(stmt.get(), 1, format_timestamp(cutoff));
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "retention", trace_id));
    if (const int step = sqlite3_step(stmt.get()); step != SQLITE_DONE) {
        return std::unexpected(failure(step, "retention", trace_id));
    }
    return static_cast<std::size_t>(sqlite3_changes(db_));
}

core::Error SqliteMemoryStore::report(core::ErrorCode code, core::SqliteErrorKind kind, std::string message,
                                      const core::TraceId& trace_id) {
    const core::Error error{code, std::move(message), trace_id};
    tel::Error("storage: {} trace_id={} code={} ({})", error.message, trace_id, static_cast<int>(code),
               error.code_name());
    telemetry_->sqlite_error(kind);
    return error;
}

core::Error SqliteMemoryStore::failure(int rc, std::string_view what, const core::TraceId& trace_id) {
    core::ErrorCode code = core::ErrorCode::storage_query_fail;
    core::SqliteErrorKind kind = core::SqliteErrorKind::query;
    switch (rc & 0xFF) {
    case SQLITE_BUSY:
    case SQLITE_LOCKED:
        code = core::ErrorCode::memory_db_busy;
        kind = core::SqliteErrorKind::busy;
        break;
    case SQLITE_CORRUPT:
    case SQLITE_NOTADB:
    case SQLITE_SCHEMA:
    case SQLITE_READONLY:
        code = core::ErrorCode::memory_schema_error;
        kind = core::SqliteErrorKind::schema;
        break;
    default:
        break;
    }
    return report(code, kind, fmt::format("{} failed: {} (sqlite {})", what, sqlite3_errmsg(db_), rc), trace_id);
}

} // namespace aw::smlq_sfw::infra::storage
