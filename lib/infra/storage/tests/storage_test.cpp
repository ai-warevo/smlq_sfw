/** @file storage_test.cpp migration, newest window, dedupe, retention, the text form of a date */

#include "storage/memory_store_factory.hpp"

#include "migrations.hpp"
#include "sqlite_memory_store.hpp"
#include "storage_time.hpp"

#include "core/trace_id.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fmt/core.h>

#include <sqlite3.h>

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace core = aw::smlq_sfw::core;
namespace storage = aw::smlq_sfw::infra::storage;

namespace {

/* Counts what the store reports; the store itself is what must call these. */
struct RecordingTelemetry final : core::ITelemetry {
    std::atomic<int> saves_ok{0};
    std::atomic<int> saves_error{0};
    std::atomic<int> reads_ok{0};
    std::atomic<int> deletes_ok{0};
    std::atomic<int> sqlite_errors{0};

    void memory_save(core::MemoryStatus status) override {
        if (status == core::MemoryStatus::ok) {
            ++saves_ok;
        } else {
            ++saves_error;
        }
    }
    void memory_read(core::MemoryStatus status) override {
        if (status == core::MemoryStatus::ok) ++reads_ok;
    }
    void memory_delete(core::MemoryStatus status) override {
        if (status == core::MemoryStatus::ok) ++deletes_ok;
    }
    void sqlite_error(core::SqliteErrorKind) override { ++sqlite_errors; }
};

/* A scratch database that removes itself: one directory per case under TMPDIR, so the owner-only directory the
   factory creates is the case's own, never the shared /tmp. */
class ScratchDatabase {
public:
    explicit ScratchDatabase(std::string name = "default")
        : root_(std::filesystem::temp_directory_path() / ("smlq_storage_" + std::move(name))) {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
        std::filesystem::create_directories(root_, error);
        REQUIRE(!error);
    }
    ~ScratchDatabase() {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
    }
    ScratchDatabase(const ScratchDatabase&) = delete;
    ScratchDatabase& operator=(const ScratchDatabase&) = delete;

    [[nodiscard]] std::string path() const { return (root_ / "state.sqlite3").string(); }

private:
    std::filesystem::path root_;
};

core::Timestamp at(std::int64_t unix_seconds) {
    return core::Timestamp{std::chrono::seconds{unix_seconds}};
}

core::MemoryMessage message(core::MessageId id, std::string text, core::Timestamp created_at,
                            core::MessageDirection direction = core::MessageDirection::incoming) {
    core::MemoryMessage value;
    value.chat_id = 7;
    value.message_id = id;
    value.sender_user_id = 11;
    value.direction = direction;
    value.text = std::move(text);
    value.created_at = created_at;
    return value;
}

core::TraceId trace() {
    return core::SequentialTraceIdSource::for_index(1);
}

/* Opens the raw file, for the facts only the schema holds (user_version, a hand-written bad row). */
sqlite3* open_raw(const std::string& path) {
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(path.c_str(), &db) == SQLITE_OK);
    return db;
}

void exec_raw(sqlite3* db, const char* sql) {
    REQUIRE(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
}

int user_version(sqlite3* db) {
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &stmt, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
    const int version = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return version;
}

} // namespace

TEST_CASE("storage: an empty database migrates to schema 1 and reopens with its rows", "[storage]") {
    ScratchDatabase scratch{"migrate"};
    auto telemetry = std::make_shared<RecordingTelemetry>();
    auto opened = storage::create_memory_store(scratch.path(), telemetry);
    REQUIRE(opened);
    REQUIRE(telemetry->saves_ok.load() == 0);

    REQUIRE((*opened)->save(trace(), message(1, "hello", at(1765000000))).result().has_value());
    REQUIRE(telemetry->saves_ok.load() == 1);

    /* A second process: the rows are on disk, and the schema version is the one migration list's size. */
    auto reopened = storage::create_memory_store(scratch.path(), telemetry);
    REQUIRE(reopened);
    auto rows = (*reopened)->recent(trace(), 7, 10).result();
    REQUIRE(rows);
    REQUIRE(rows->size() == 1);
    REQUIRE(rows->at(0).text == "hello");
    REQUIRE(rows->at(0).direction == core::MessageDirection::incoming);
    REQUIRE(rows->at(0).source == "live");
    REQUIRE(rows->at(0).created_at == at(1765000000));

    sqlite3* raw = open_raw(scratch.path());
    REQUIRE(user_version(raw) == static_cast<int>(storage::migrations().size()));
    sqlite3_close(raw);
}

TEST_CASE("storage: the newest window is bounded and newest first, and a duplicate keeps one row", "[storage]") {
    ScratchDatabase scratch{"window"};
    auto telemetry = std::make_shared<RecordingTelemetry>();
    auto store = storage::create_memory_store(scratch.path(), telemetry);
    REQUIRE(store);

    for (core::MessageId i = 0; i < 30; ++i) {
        REQUIRE((*store)->save(trace(), message(i, fmt::format("m{}", i), at(1765000000 + i))).result());
    }
    /* A redelivery of the same (chat, message) is not a second row. */
    REQUIRE((*store)->save(trace(), message(29, "again", at(1765000100))).result());
    auto rows = (*store)->recent(trace(), 7, 24).result();
    REQUIRE(rows);
    REQUIRE(rows->size() == 24);
    REQUIRE(rows->at(0).message_id == 29);
    REQUIRE(rows->at(0).text == "m29"); /* the first write wins */
    REQUIRE(rows->at(23).message_id == 6);
    REQUIRE(telemetry->reads_ok.load() == 1);
}

TEST_CASE("storage: retention removes only messages older than the cutoff", "[storage]") {
    ScratchDatabase scratch{"retention"};
    auto telemetry = std::make_shared<RecordingTelemetry>();
    auto store = storage::create_memory_store(scratch.path(), telemetry);
    REQUIRE(store);

    REQUIRE((*store)->save(trace(), message(1, "old", at(1000))).result());
    REQUIRE((*store)->save(trace(), message(2, "new", at(2000))).result());

    auto removed = (*store)->remove_older_than(trace(), at(1500)).result();
    REQUIRE(removed);
    REQUIRE(*removed == 1);
    REQUIRE(telemetry->deletes_ok.load() == 1);

    auto rows = (*store)->recent(trace(), 7, 10).result();
    REQUIRE(rows);
    REQUIRE(rows->size() == 1);
    REQUIRE(rows->at(0).text == "new");
}

TEST_CASE("storage: a database from a newer build is refused, never written", "[storage]") {
    ScratchDatabase scratch{"newer"};
    {
        sqlite3* raw = open_raw(scratch.path());
        exec_raw(raw, "PRAGMA user_version = 99");
        sqlite3_close(raw);
    }
    auto telemetry = std::make_shared<RecordingTelemetry>();
    auto opened = storage::create_memory_store(scratch.path(), telemetry);
    REQUIRE_FALSE(opened);
    REQUIRE(opened.error().code == core::ErrorCode::memory_schema_error);
    REQUIRE(telemetry->sqlite_errors.load() == 1);
}

TEST_CASE("storage: a created_at this store did not write is a schema error, not a quiet default", "[storage]") {
    ScratchDatabase scratch{"corrupt-row"};
    auto telemetry = std::make_shared<RecordingTelemetry>();
    auto store = storage::create_memory_store(scratch.path(), telemetry);
    REQUIRE(store);
    {
        sqlite3* raw = open_raw(scratch.path());
        exec_raw(raw, "INSERT INTO conversation_messages (chat_id, message_id, sender_user_id, direction, text, "
                      "created_at) VALUES (7, 1, 11, 'in', 'x', 'not-a-time')");
        sqlite3_close(raw);
    }
    auto rows = (*store)->recent(trace(), 7, 10).result();
    REQUIRE_FALSE(rows);
    REQUIRE(rows.error().code == core::ErrorCode::memory_schema_error);
}

TEST_CASE("storage: a message date is the fixed-width ISO-8601 text both ways", "[storage]") {
    const auto value = at(1765249200); /* 2025-12-09T03:00:00Z */
    REQUIRE(storage::format_timestamp(value) == "2025-12-09T03:00:00Z");
    REQUIRE(storage::parse_timestamp("2025-12-09T03:00:00Z") == value);
    /* Truncated to whole seconds, which is what the schema orders by. */
    const core::Timestamp with_millis{std::chrono::milliseconds{1765249200123}};
    REQUIRE(storage::format_timestamp(with_millis) == "2025-12-09T03:00:00Z");
    REQUIRE_FALSE(storage::parse_timestamp("2025-13-09T03:00:00Z"));
    REQUIRE_FALSE(storage::parse_timestamp("2025-12-09"));
}
