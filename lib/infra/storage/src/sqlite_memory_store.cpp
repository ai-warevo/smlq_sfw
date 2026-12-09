/** @file sqlite_memory_store.cpp The IMemoryStore over SQLite: insert with dedupe, newest window, embeddings, the
    bounded semantic search, retention delete, and the facts upsert and floor.

    Every statement runs under one mutex on the calling coroutine's thread: a local file's write is microseconds, and
    a busy database is bounded by the factory's 5 s busy timeout. */
/* ponytail: a busy wait blocks a pool thread — a storage thread if it ever starves the pool. */

#include "sqlite_memory_store.hpp"

#include "storage_time.hpp"

#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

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

/* The embedding is keyed by the message row, which `SELECT id ... WHERE chat_id/message_id` finds: the caller has
   just stored the message, and a message retention already deleted inserts nothing instead of failing the write.
   `created_at` is SQLite's own clock in the store's fixed-width form, so no ambient C++ time gets into the row. */
constexpr const char* kInsertEmbedding =
    "INSERT INTO embeddings (message_row_id, model, dimension, vector, created_at) "
    "SELECT id, ?, ?, ?, strftime('%Y-%m-%dT%H:%M:%SZ','now') FROM conversation_messages "
    "WHERE chat_id = ? AND message_id = ? "
    "ON CONFLICT(message_row_id) DO UPDATE SET model = excluded.model, dimension = excluded.dimension, "
    "vector = excluded.vector, created_at = excluded.created_at";
/* The bounded candidate window: the newest kSearchCandidates embedded rows of one chat, of the query's own model and
   dimension. The join filters first, so the LIMIT counts comparable rows, not messages that happen to have none. */
constexpr const char* kSelectSearch =
    "SELECT m.chat_id, m.message_id, m.sender_user_id, m.direction, m.text, m.created_at, "
    "m.source, e.dimension, e.vector "
    "FROM conversation_messages m JOIN embeddings e ON e.message_row_id = m.id "
    "WHERE m.chat_id = ? AND e.model = ? AND e.dimension = ? "
    "ORDER BY m.created_at DESC, m.id DESC LIMIT ?";

/* One statement carries the fact store's two rules: `(chat_id, key)` is the row (a new value updates it instead of
   appending), and the `WHERE` clause on the update is the higher-confidence-wins contract — a less confident write
   leaves the stored value, confidence and `updated_at` untouched. `updated_at` is SQLite's own clock in the store's
   fixed-width text form, as an embedding's `created_at` is, so no caller needs a clock. */
constexpr const char* kUpsertFact =
    "INSERT INTO facts (chat_id, key, value, confidence, source_message_id, updated_at) "
    "VALUES (?, ?, ?, ?, ?, strftime('%Y-%m-%dT%H:%M:%SZ','now')) "
    "ON CONFLICT(chat_id, key) DO UPDATE SET "
    "value = excluded.value, confidence = excluded.confidence, "
    "source_message_id = excluded.source_message_id, updated_at = excluded.updated_at "
    "WHERE excluded.confidence >= facts.confidence";
/* The floor is compared in the statement, so the caller adds no second opinion; `id` breaks a tie of writes inside one
   clock second, because `updated_at` is whole seconds. */
constexpr const char* kSelectFacts = "SELECT chat_id, key, value, confidence, source_message_id, updated_at FROM facts "
                                     "WHERE chat_id = ? AND confidence >= ? ORDER BY updated_at DESC, id DESC LIMIT ?";

/* The BLOB is the hash-free float32 array of the host's own order. Both supported platforms are little-endian; a
   big-endian port would have to byte-swap here, and the assertion is what says so instead of silently misreading. */
static_assert(std::endian::native == std::endian::little);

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

/* SQLITE_TRANSIENT for the same reason: the encoded vector is a temporary the statement must copy. */
int bind_blob(sqlite3_stmt* stmt, int index, const std::vector<std::uint8_t>& bytes) {
    return sqlite3_bind_blob(stmt, index, bytes.data(), static_cast<int>(bytes.size()), SQLITE_TRANSIENT);
}

/* A fact whose message was not kept binds SQL NULL, which is what its column is for. */
int bind_optional_i64(sqlite3_stmt* stmt, int index, const std::optional<core::MessageId>& value) {
    return value ? sqlite3_bind_int64(stmt, index, *value) : sqlite3_bind_null(stmt, index);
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

/* 0..1 and a real number: a NaN or an infinity is no place on the confidence scale, and SQLite would store a NaN as
   NULL rather than refuse it, so the check has to happen before the bind. */
bool confidence_in_range(double value) {
    return std::isfinite(value) && value >= 0.0 && value <= 1.0;
}

/* The one refusal of a confidence outside 0..1, logged like every other failure. It is no SQLite refusal — the
   statement never runs — so it counts no `sqlite_errors_total`. */
core::Error invalid_confidence(std::string_view what, double value, const core::TraceId& trace_id) {
    const core::Error error{core::ErrorCode::fact_confidence_invalid,
                            fmt::format("{}: confidence {} is outside 0..1", what, value), trace_id};
    tel::Error("storage: {} trace_id={} code={} ({})", error.message, trace_id, static_cast<int>(error.code),
               error.code_name());
    return error;
}

std::optional<std::vector<std::uint8_t>> encode_vector(const std::vector<float>& vector) {
    if (vector.size() > static_cast<std::size_t>(std::numeric_limits<int>::max()) / sizeof(float)) return std::nullopt;
    std::vector<std::uint8_t> bytes(vector.size() * sizeof(float));
    if (!vector.empty()) std::memcpy(bytes.data(), vector.data(), bytes.size());
    return bytes;
}

/* A row that is not exactly `dimension` floats is a BLOB this store did not write: skipped, never reinterpreted. */
std::optional<std::vector<float>> decode_vector(const void* blob, int bytes, std::size_t dimension) {
    if (blob == nullptr || bytes < 0) return std::nullopt;
    if (static_cast<std::size_t>(bytes) != dimension * sizeof(float)) return std::nullopt;
    std::vector<float> vector(dimension);
    if (!vector.empty()) std::memcpy(vector.data(), blob, static_cast<std::size_t>(bytes));
    return vector;
}

/* Cosine similarity, or nullopt for a pair that cannot be compared: a non-finite component or a zero-norm vector has
   no direction, and a NaN score cannot be ranked. Not one division per component: the norms are summed and there are
   two roots, because a 32x768 dot product runs on every message and this is the one arithmetic in that path. */
std::optional<double> cosine(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.size() != b.size() || a.empty()) return std::nullopt;
    double dot = 0.0;
    double norm_a = 0.0;
    double norm_b = 0.0;
    for (std::size_t index = 0; index < a.size(); ++index) {
        if (!std::isfinite(a.at(index)) || !std::isfinite(b.at(index))) return std::nullopt;
        dot += static_cast<double>(a.at(index)) * static_cast<double>(b.at(index));
        norm_a += static_cast<double>(a.at(index)) * static_cast<double>(a.at(index));
        norm_b += static_cast<double>(b.at(index)) * static_cast<double>(b.at(index));
    }
    if (norm_a == 0.0 || norm_b == 0.0) return std::nullopt;
    return dot / (std::sqrt(norm_a) * std::sqrt(norm_b));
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

aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>
SqliteMemoryStore::save_embedding(core::TraceId trace_id, core::ChatId chat_id, core::MessageId message_id,
                                  std::string model, std::vector<float> vector) {
    auto result = save_embedding_now(trace_id, chat_id, message_id, model, vector);
    telemetry_->memory_save(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

std::expected<void, core::Error> SqliteMemoryStore::save_embedding_now(const core::TraceId& trace_id,
                                                                       core::ChatId chat_id, core::MessageId message_id,
                                                                       const std::string& model,
                                                                       const std::vector<float>& vector) {
    std::scoped_lock lock(mutex_);
    const auto bytes = encode_vector(vector);
    if (!bytes) {
        return std::unexpected(report(core::ErrorCode::storage_query_fail, core::SqliteErrorKind::query,
                                      "embedding: the vector is too large for one BLOB", trace_id));
    }
    Statement stmt(db_, kInsertEmbedding);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "save_embedding", trace_id));
    int rc = bind_text(stmt.get(), 1, model);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 2, static_cast<std::int64_t>(vector.size()));
    if (rc == SQLITE_OK) rc = bind_blob(stmt.get(), 3, *bytes);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 4, chat_id);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 5, message_id);
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "save_embedding", trace_id));
    rc = sqlite3_step(stmt.get());
    if (rc != SQLITE_DONE) return std::unexpected(failure(rc, "save_embedding", trace_id));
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

aw::tpl::threading::tasks::Task<std::expected<std::vector<core::SearchHit>, core::Error>>
SqliteMemoryStore::similar_messages(core::TraceId trace_id, core::ChatId chat_id, std::string model,
                                    std::vector<float> query, std::size_t limit) {
    auto result = search_now(trace_id, chat_id, model, query, limit);
    telemetry_->memory_read(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

/* ponytail: application-side cosine over the newest 32 rows — a vector extension or pgvector if the window binds. */
std::expected<std::vector<core::SearchHit>, core::Error>
SqliteMemoryStore::search_now(const core::TraceId& trace_id, core::ChatId chat_id, const std::string& model,
                              const std::vector<float>& query, std::size_t limit) {
    if (query.empty() || limit == 0) return std::vector<core::SearchHit>{};
    const std::size_t dimension = query.size();
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kSelectSearch);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "similar_messages", trace_id));
    int rc = bind_i64(stmt.get(), 1, chat_id);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 2, model);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 3, static_cast<std::int64_t>(dimension));
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 4, static_cast<std::int64_t>(core::kSearchCandidates));
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "similar_messages", trace_id));

    std::vector<core::SearchHit> hits;
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        const auto created = parse_timestamp(column_text(stmt.get(), 5));
        if (!created) {
            return std::unexpected(report(core::ErrorCode::memory_schema_error, core::SqliteErrorKind::schema,
                                          "similar_messages: stored created_at is not the store's ISO-8601 form",
                                          trace_id));
        }
        const auto vector =
            decode_vector(sqlite3_column_blob(stmt.get(), 8), sqlite3_column_bytes(stmt.get(), 8), dimension);
        if (!vector) continue;
        const auto score = cosine(query, *vector);
        if (!score) continue;
        core::SearchHit hit;
        hit.message.chat_id = sqlite3_column_int64(stmt.get(), 0);
        hit.message.message_id = sqlite3_column_int64(stmt.get(), 1);
        hit.message.sender_user_id = sqlite3_column_int64(stmt.get(), 2);
        hit.message.direction =
            column_text(stmt.get(), 3) == "out" ? core::MessageDirection::outgoing : core::MessageDirection::incoming;
        hit.message.text = column_text(stmt.get(), 4);
        hit.message.created_at = *created;
        hit.message.source = column_text(stmt.get(), 6);
        hit.score = static_cast<float>(*score);
        hits.push_back(std::move(hit));
    }
    if (rc != SQLITE_DONE) return std::unexpected(failure(rc, "similar_messages", trace_id));
    std::ranges::sort(
        hits, [](const core::SearchHit& left, const core::SearchHit& right) { return left.score > right.score; });
    if (hits.size() > limit) hits.resize(limit);
    return hits;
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

aw::tpl::threading::tasks::Task<std::expected<void, core::Error>> SqliteMemoryStore::upsert_fact(core::TraceId trace_id,
                                                                                                 core::UserFact fact) {
    auto result = upsert_fact_now(trace_id, fact);
    telemetry_->memory_save(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

std::expected<void, core::Error> SqliteMemoryStore::upsert_fact_now(const core::TraceId& trace_id,
                                                                    const core::UserFact& fact) {
    if (!confidence_in_range(fact.confidence))
        return std::unexpected(invalid_confidence("upsert_fact", fact.confidence, trace_id));
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kUpsertFact);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "upsert_fact", trace_id));
    int rc = bind_i64(stmt.get(), 1, fact.chat_id);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 2, fact.key);
    if (rc == SQLITE_OK) rc = bind_text(stmt.get(), 3, fact.value);
    if (rc == SQLITE_OK) rc = sqlite3_bind_double(stmt.get(), 4, fact.confidence);
    if (rc == SQLITE_OK) rc = bind_optional_i64(stmt.get(), 5, fact.source_message_id);
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "upsert_fact", trace_id));
    if (const int step = sqlite3_step(stmt.get()); step != SQLITE_DONE) {
        return std::unexpected(failure(step, "upsert_fact", trace_id));
    }
    return {};
}

aw::tpl::threading::tasks::Task<std::expected<std::vector<core::UserFact>, core::Error>>
SqliteMemoryStore::facts_for(core::TraceId trace_id, core::ChatId chat_id, double min_confidence, std::size_t limit) {
    auto result = facts_now(trace_id, chat_id, min_confidence, limit);
    telemetry_->memory_read(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

std::expected<std::vector<core::UserFact>, core::Error> SqliteMemoryStore::facts_now(const core::TraceId& trace_id,
                                                                                     core::ChatId chat_id,
                                                                                     double min_confidence,
                                                                                     std::size_t limit) {
    if (!confidence_in_range(min_confidence)) {
        return std::unexpected(invalid_confidence("facts_for", min_confidence, trace_id));
    }
    if (limit == 0) return std::vector<core::UserFact>{};
    std::scoped_lock lock(mutex_);
    Statement stmt(db_, kSelectFacts);
    if (stmt.rc() != SQLITE_OK) return std::unexpected(failure(stmt.rc(), "facts_for", trace_id));
    int rc = bind_i64(stmt.get(), 1, chat_id);
    if (rc == SQLITE_OK) rc = sqlite3_bind_double(stmt.get(), 2, min_confidence);
    if (rc == SQLITE_OK) rc = bind_i64(stmt.get(), 3, static_cast<std::int64_t>(limit));
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "facts_for", trace_id));

    std::vector<core::UserFact> rows;
    while ((rc = sqlite3_step(stmt.get())) == SQLITE_ROW) {
        core::UserFact fact;
        fact.chat_id = sqlite3_column_int64(stmt.get(), 0);
        fact.key = column_text(stmt.get(), 1);
        fact.value = column_text(stmt.get(), 2);
        fact.confidence = sqlite3_column_double(stmt.get(), 3);
        if (sqlite3_column_type(stmt.get(), 4) != SQLITE_NULL)
            fact.source_message_id = sqlite3_column_int64(stmt.get(), 4);
        const auto updated = parse_timestamp(column_text(stmt.get(), 5));
        if (!updated) {
            return std::unexpected(report(core::ErrorCode::memory_schema_error, core::SqliteErrorKind::schema,
                                          "facts_for: stored updated_at is not the store's ISO-8601 form", trace_id));
        }
        fact.updated_at = *updated;
        rows.push_back(std::move(fact));
    }
    if (rc != SQLITE_DONE) return std::unexpected(failure(rc, "facts_for", trace_id));
    return rows;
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
