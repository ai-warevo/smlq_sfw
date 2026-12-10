/** @file sqlite_mood_store.cpp The mood half of SqliteMemoryStore: one chat's row, read back and replaced */

/* Split from sqlite_memory_store.cpp for the 500-line ceiling, as the personality half was: the row is its own table
   with its own contract, and the class is still one object over one connection and one mutex. */

#include "sqlite_memory_store.hpp"

#include "sqlite_statement.hpp"
#include "storage_time.hpp"

#include <sqlite3.h>

#include <optional>

namespace aw::smlq_sfw::infra::storage {

namespace {

/* `chat_id` is the key, so the upsert replaces the chat's one row: a write never appends, and the four columns move
   together with the instant the engine wrote them. */
constexpr const char* kSelectMood = "SELECT chat_id, valence, arousal, energy, updated_at FROM mood_state "
                                    "WHERE chat_id = ?";
constexpr const char* kUpsertMood =
    "INSERT INTO mood_state (chat_id, valence, arousal, energy, updated_at) VALUES (?, ?, ?, ?, ?) "
    "ON CONFLICT(chat_id) DO UPDATE SET valence = excluded.valence, arousal = excluded.arousal, "
    "energy = excluded.energy, updated_at = excluded.updated_at";

} // namespace

aw::tpl::threading::tasks::Task<std::expected<std::optional<core::MoodRecord>, core::Error>>
SqliteMemoryStore::mood_state(core::TraceId trace_id, core::ChatId chat_id) {
    auto result = mood_now(trace_id, chat_id);
    telemetry_->memory_read(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

/* A chat with no row is an empty optional — the ordinary first message — and a row whose `updated_at` is not the
   store's form is the schema error every table answers with, never a guessed instant. The components are answered as
   stored: Brain owns their bounds. */
std::expected<std::optional<core::MoodRecord>, core::Error> SqliteMemoryStore::mood_now(const core::TraceId& trace_id,
                                                                                        core::ChatId chat_id) {
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kSelectMood);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "mood_state", trace_id));
    int rc = bind_i64(stmt.get(), 1, chat_id);
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "mood_state", trace_id));
    rc = sqlite3_step(stmt.get());
    if (rc == SQLITE_DONE) return std::optional<core::MoodRecord>{};
    if (rc != SQLITE_ROW) return std::unexpected(failure(rc, "mood_state", trace_id));

    core::MoodRecord loaded;
    loaded.chat_id = sqlite3_column_int64(stmt.get(), 0);
    loaded.valence = sqlite3_column_double(stmt.get(), 1);
    loaded.arousal = sqlite3_column_double(stmt.get(), 2);
    loaded.energy = sqlite3_column_double(stmt.get(), 3);
    const auto updated = parse_timestamp(column_text(stmt.get(), 4));
    if (!updated) {
        return std::unexpected(report(core::ErrorCode::memory_schema_error, core::SqliteErrorKind::schema,
                                      "mood_state: stored updated_at is not the store's ISO-8601 form", trace_id));
    }
    loaded.updated_at = *updated;
    return loaded;
}

aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>
SqliteMemoryStore::save_mood_state(core::TraceId trace_id, core::MoodRecord record) {
    auto result = save_mood_now(trace_id, record);
    telemetry_->memory_save(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

std::expected<void, core::Error> SqliteMemoryStore::save_mood_now(const core::TraceId& trace_id,
                                                                  const core::MoodRecord& record) {
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kUpsertMood);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "save_mood_state", trace_id));
    int rc = bind_i64(stmt.get(), 1, record.chat_id);
    if (rc == SQLITE_OK) rc = sqlite3_bind_double(stmt.get(), 2, record.valence);
    if (rc == SQLITE_OK) rc = sqlite3_bind_double(stmt.get(), 3, record.arousal);
    if (rc == SQLITE_OK) rc = sqlite3_bind_double(stmt.get(), 4, record.energy);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 5, format_timestamp(record.updated_at));
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "save_mood_state", trace_id));
    if (const int step = sqlite3_step(stmt.get()); step != SQLITE_DONE) {
        return std::unexpected(failure(step, "save_mood_state", trace_id));
    }
    return {};
}

} // namespace aw::smlq_sfw::infra::storage
