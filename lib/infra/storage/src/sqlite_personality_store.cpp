/** @file sqlite_personality_store.cpp The personality half of SqliteMemoryStore: the newest approved version with its
    examples, and the one transaction that appends the next version */

/* Split from sqlite_memory_store.cpp when the conversation store crossed the 500-line ceiling: the profile is a
   separate table pair with its own contract, and the class is still one object over one connection and one mutex. */

#include "sqlite_memory_store.hpp"

#include "sqlite_statement.hpp"
#include "storage_time.hpp"

#include <sqlite3.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace aw::smlq_sfw::infra::storage {

namespace {

/* The profile is append-only, so the newest version is the current one and `LIMIT 1` reads it: two statements, both
   under the one mutex, so a read never sees a version written between them. The examples come in approval order. */
constexpr const char* kSelectProfile =
    "SELECT version, system_prompt, approved_at FROM personality_profile ORDER BY version DESC LIMIT 1";
constexpr const char* kSelectExamples = "SELECT text, mood FROM personality_example WHERE version = ? ORDER BY id";
constexpr const char* kInsertProfile =
    "INSERT INTO personality_profile (version, system_prompt, approved_at) VALUES (?, ?, ?)";
constexpr const char* kInsertExample = "INSERT INTO personality_example (version, text, mood) VALUES (?, ?, ?)";

} // namespace

aw::tpl::threading::tasks::Task<std::expected<std::optional<core::PersonalityProfile>, core::Error>>
SqliteMemoryStore::current_personality(core::TraceId trace_id) {
    auto result = personality_now(trace_id);
    telemetry_->memory_read(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

/* No profile at all is an empty optional: the first run of a fresh database, which the reply path answers with the
   configured persona. A row this store cannot read back is the schema error, never an empty answer. */
std::expected<std::optional<core::PersonalityProfile>, core::Error>
SqliteMemoryStore::personality_now(const core::TraceId& trace_id) {
    std::scoped_lock lock(mutex_);
    Statement profile(db_, kSelectProfile);
    if (profile.rc() != SQLITE_OK) return std::unexpected(failure(profile.rc(), "current_personality", trace_id));
    int rc = sqlite3_step(profile.get());
    if (rc == SQLITE_DONE) return std::optional<core::PersonalityProfile>{};
    if (rc != SQLITE_ROW) return std::unexpected(failure(rc, "current_personality", trace_id));

    core::PersonalityProfile loaded;
    loaded.version.version = sqlite3_column_int64(profile.get(), 0);
    loaded.version.system_prompt = column_text(profile.get(), 1);
    const auto approved = parse_timestamp(column_text(profile.get(), 2));
    if (!approved) {
        return std::unexpected(report(core::ErrorCode::memory_schema_error, core::SqliteErrorKind::schema,
                                      "current_personality: stored approved_at is not the store's ISO-8601 form",
                                      trace_id));
    }
    loaded.version.approved_at = *approved;

    Statement examples(db_, kSelectExamples);
    if (examples.rc() != SQLITE_OK) return std::unexpected(failure(examples.rc(), "current_personality", trace_id));
    rc = bind_i64(examples.get(), 1, loaded.version.version);
    if (rc != SQLITE_OK) return std::unexpected(failure(rc, "current_personality", trace_id));
    while ((rc = sqlite3_step(examples.get())) == SQLITE_ROW) {
        loaded.examples.push_back(
            core::StyleExample{.text = column_text(examples.get(), 0), .mood = column_text(examples.get(), 1)});
    }
    if (rc != SQLITE_DONE) return std::unexpected(failure(rc, "current_personality", trace_id));
    return loaded;
}

aw::tpl::threading::tasks::Task<std::expected<void, core::Error>>
SqliteMemoryStore::save_personality_profile(core::TraceId trace_id, core::ProfileVersion version,
                                            std::vector<core::StyleExample> examples) {
    auto result = save_personality_now(trace_id, version, examples);
    telemetry_->memory_save(result ? core::MemoryStatus::ok : core::MemoryStatus::error);
    co_return result;
}

/* One transaction over both tables: a version that failed halfway leaves neither the row nor an example, and the
   primary key is what refuses a second approval of the same number. */
std::expected<void, core::Error>
SqliteMemoryStore::save_personality_now(const core::TraceId& trace_id, const core::ProfileVersion& version,
                                        const std::vector<core::StyleExample>& examples) {
    std::scoped_lock lock(mutex_);
    if (const int rc = sqlite3_exec(db_, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr); rc != SQLITE_OK) {
        return std::unexpected(failure(rc, "save_personality_profile", trace_id));
    }
    /* The Error is built before the rollback, because the rollback replaces SQLite's message. */
    const auto reject = [this, &trace_id](int rc) {
        const auto error = failure(rc, "save_personality_profile", trace_id);
        (void)sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
        return std::unexpected(error);
    };
    {
        Statement profile(db_, kInsertProfile);
        if (profile.rc() != SQLITE_OK) return reject(profile.rc());
        int rc = bind_i64(profile.get(), 1, version.version);
        if (rc == SQLITE_OK) rc = bind_text(profile.get(), 2, version.system_prompt);
        if (rc == SQLITE_OK) rc = bind_text(profile.get(), 3, format_timestamp(version.approved_at));
        if (rc != SQLITE_OK) return reject(rc);
        if (const int step = sqlite3_step(profile.get()); step != SQLITE_DONE) return reject(step);
    }
    for (const auto& example : examples) {
        Statement row(db_, kInsertExample);
        if (row.rc() != SQLITE_OK) return reject(row.rc());
        int rc = bind_i64(row.get(), 1, version.version);
        if (rc == SQLITE_OK) rc = bind_text(row.get(), 2, example.text);
        if (rc == SQLITE_OK) rc = bind_text(row.get(), 3, example.mood);
        if (rc != SQLITE_OK) return reject(rc);
        if (const int step = sqlite3_step(row.get()); step != SQLITE_DONE) return reject(step);
    }
    if (const int rc = sqlite3_exec(db_, "COMMIT", nullptr, nullptr, nullptr); rc != SQLITE_OK) {
        const auto error = failure(rc, "save_personality_profile", trace_id);
        (void)sqlite3_exec(db_, "ROLLBACK", nullptr, nullptr, nullptr);
        return std::unexpected(error);
    }
    return {};
}

} // namespace aw::smlq_sfw::infra::storage
