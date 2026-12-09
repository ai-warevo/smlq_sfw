/** @file testing.hpp RecordingTelemetry, LogCapture, ScratchExport and the export-file helpers of the import tests */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef STORAGE_TESTS_TESTING_HPP
#define STORAGE_TESTS_TESTING_HPP

/* Test support for a store test that writes its own files. Lives in tests/, not include/: it is the production
   collaborators with the real-time and console elements replaced by deterministic ones. */

#include "core/telemetry/itelemetry.hpp"
#include "core/trace_id.hpp"
#include "core/types.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fmt/core.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/spdlog.h>

#include <sqlite3.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::infra::storage::testing {

/* Counts what the importer and its own store report; the production code is what must call these. */
struct RecordingTelemetry final : core::ITelemetry {
    std::atomic<int> saves_ok{0};
    std::atomic<int> reads_ok{0};
    std::atomic<int> imported{0};
    std::atomic<int> skipped{0};
    std::atomic<int> quarantined{0};
    std::atomic<int> batches{0};

    void memory_save(core::MemoryStatus status) override {
        if (status == core::MemoryStatus::ok) ++saves_ok;
    }
    void memory_read(core::MemoryStatus status) override {
        if (status == core::MemoryStatus::ok) ++reads_ok;
    }
    void history_import_record(core::HistoryImportStatus status) override {
        switch (status) {
        case core::HistoryImportStatus::imported:
            ++imported;
            break;
        case core::HistoryImportStatus::skipped:
            ++skipped;
            break;
        case core::HistoryImportStatus::quarantined:
            ++quarantined;
            break;
        }
    }
    void history_import_batch() override { ++batches; }
};

/* Captures what the importer logs for one case: telemetry::Logger writes through spdlog's default logger, so a logger
   with this sink installed as the default sees every line. Declare it before anything that logs. */
class LogCapture final {
public:
    LogCapture()
        : sink_(std::make_shared<Sink>()),
          previous_(spdlog::default_logger()) {
        auto logger = std::make_shared<spdlog::logger>("capture", sink_);
        logger->set_level(spdlog::level::trace);
        spdlog::set_default_logger(std::move(logger));
    }
    ~LogCapture() { spdlog::set_default_logger(previous_); }
    LogCapture(const LogCapture&) = delete;
    LogCapture& operator=(const LogCapture&) = delete;

    /* The first line logged at `level` that contains `what`, or empty: a Warn is asserted as a Warn, not merely as
       some line. */
    [[nodiscard]] std::string line_containing(spdlog::level::level_enum level, std::string_view what) {
        for (const auto& line : sink_->lines()) {
            if (line.contains(what) && line.starts_with(fmt::format("[{}] ", spdlog::level::to_string_view(level))))
                return line;
        }
        return {};
    }

    /* True when any line, at any level, contains `what`: what the import must never log is asserted this way. */
    [[nodiscard]] bool any_line_contains(std::string_view what) {
        const auto lines = sink_->lines();
        return std::ranges::any_of(lines, [what](const std::string& line) { return line.contains(what); });
    }

private:
    class Sink final : public spdlog::sinks::base_sink<std::mutex> {
    public:
        [[nodiscard]] std::vector<std::string> lines() {
            std::scoped_lock lock(mutex_);
            return lines_;
        }

    protected:
        /* Runs under base_sink's mutex_, the one lines() takes. */
        void sink_it_(const spdlog::details::log_msg& msg) override {
            lines_.push_back(fmt::format("[{}] {}", spdlog::level::to_string_view(msg.level), msg.payload));
        }
        void flush_() override {}

    private:
        std::vector<std::string> lines_;
    };

    std::shared_ptr<Sink> sink_;
    std::shared_ptr<spdlog::logger> previous_;
};

/* One case's export file in its own directory under TMPDIR, removed when the case ends. */
class ScratchExport {
public:
    explicit ScratchExport(std::string name = "default")
        : root_(std::filesystem::temp_directory_path() / ("smlq_import_" + std::move(name))) {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
        std::filesystem::create_directories(root_, error);
        REQUIRE(!error);
    }
    ~ScratchExport() {
        std::error_code error;
        std::filesystem::remove_all(root_, error);
    }
    ScratchExport(const ScratchExport&) = delete;
    ScratchExport& operator=(const ScratchExport&) = delete;

    [[nodiscard]] std::string database() const { return (root_ / "state.sqlite3").string(); }
    [[nodiscard]] std::string file(std::string_view name = "result.json") const { return (root_ / name).string(); }

    /* Writes `contents` as the export the importer is pointed at, and returns its path. */
    [[nodiscard]] std::string write(std::string contents, std::string_view name = "result.json") const {
        std::ofstream out{file(name), std::ios::binary};
        out << contents;
        out.close();
        return file(name);
    }

private:
    std::filesystem::path root_;
};

inline core::Timestamp at(std::int64_t unix_seconds) {
    return core::Timestamp{std::chrono::seconds{unix_seconds}};
}

inline core::TraceId trace() {
    return core::SequentialTraceIdSource::for_index(1);
}

/* A full export with one chat (id 7) and `messages` already rendered as the array's contents. An export with no
   personal information is the single-chat shape, which names no owner. */
inline std::string export_text(const std::string& messages, std::string_view owner = "42") {
    return fmt::format(
        R"({{"about":"x","personal_information":{{"user_id":{}}},"chats":{{"list":[{{"id":7,"type":"personal_chat",
        "messages":[{}]}}]}}}})",
        owner, messages);
}

inline std::string join(const std::vector<std::string>& parts) {
    std::string joined;
    for (const auto& part : parts) {
        if (!joined.empty()) joined += ',';
        joined += part;
    }
    return joined;
}

/* One message; `text` is the JSON its field holds, so a case can pass a string or the entity array. `date` is the
   local wall clock an export writes and `date_unixtime` the instant the store must keep. */
inline std::string message_json(std::int64_t id, std::string_view text, std::int64_t unix_seconds,
                                std::string_view from_id = "user99") {
    return fmt::format(
        R"({{"id":{},"type":"message","date":"2020-01-01T07:00:00","date_unixtime":"{}","from":"x","from_id":"{}","text":{}}})",
        id, unix_seconds, from_id, text);
}

/* Opens the raw file for the cursor and for a hand-written rewind, which is how an interrupted import is posed. */
inline sqlite3* open_raw(const std::string& path) {
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(path.c_str(), &db) == SQLITE_OK);
    return db;
}

inline void exec_raw(sqlite3* db, const char* sql) {
    REQUIRE(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
}

/* The one cursor row's key, or empty when the table holds none. */
inline std::string cursor_key(sqlite3* db) {
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(sqlite3_prepare_v2(db, "SELECT last_record_key FROM import_cursor", -1, &stmt, nullptr) == SQLITE_OK);
    std::string key;
    if (sqlite3_step(stmt) == SQLITE_ROW) {
        const auto* text = sqlite3_column_text(stmt, 0);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast) — SQLite's text comes back as unsigned char
        if (text != nullptr) key = reinterpret_cast<const char*>(text);
    }
    sqlite3_finalize(stmt);
    return key;
}

inline int row_count(sqlite3* db) {
    sqlite3_stmt* stmt = nullptr;
    REQUIRE(sqlite3_prepare_v2(db, "SELECT count(*) FROM conversation_messages", -1, &stmt, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_step(stmt) == SQLITE_ROW);
    const int count = sqlite3_column_int(stmt, 0);
    sqlite3_finalize(stmt);
    return count;
}

} // namespace aw::smlq_sfw::infra::storage::testing

#endif // STORAGE_TESTS_TESTING_HPP
