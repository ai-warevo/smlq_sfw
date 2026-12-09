/** @file sqlite_memory_store_factory.cpp create_memory_store: create the owner-only directory, open the file,
    pin its pragmas and migrate it; a failure is storage_unavailable or memory_schema_error, logged here. */

#include "storage/memory_store_factory.hpp"

#include "migrations.hpp"
#include "sqlite_memory_store.hpp"

#include "platform/private_dir.hpp"
#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <filesystem>
#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::infra::storage {

namespace {

core::Error startup_failure(core::ErrorCode code, std::string message, std::shared_ptr<core::ITelemetry> telemetry) {
    const core::Error error{code, std::move(message)};
    tel::Error("storage: {} code={} ({})", error.message, static_cast<int>(code), error.code_name());
    telemetry->sqlite_error(core::SqliteErrorKind::schema);
    return error;
}

bool pragma(sqlite3* db, const char* statement) {
    return sqlite3_exec(db, statement, nullptr, nullptr, nullptr) == SQLITE_OK;
}

} // namespace

std::expected<std::shared_ptr<core::IMemoryStore>, core::Error>
create_memory_store(std::string_view db_path, std::shared_ptr<core::ITelemetry> telemetry) {
    const std::filesystem::path path{std::string{db_path}};
    if (path.has_parent_path()) {
        auto directory = platform::ensure_private_directory(path.parent_path());
        if (!directory) {
            return std::unexpected(
                startup_failure(core::ErrorCode::storage_unavailable,
                                fmt::format("cannot create the database directory '{}': {}",
                                            path.parent_path().string(), directory.error().message()),
                                telemetry));
        }
    }

    sqlite3* db = nullptr;
    const std::string file{db_path};
    if (sqlite3_open_v2(file.c_str(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE, nullptr) != SQLITE_OK) {
        const std::string message = db != nullptr ? sqlite3_errmsg(db) : "out of memory";
        if (db != nullptr) sqlite3_close(db);
        return std::unexpected(startup_failure(core::ErrorCode::storage_unavailable,
                                               fmt::format("cannot open '{}': {}", file, message), telemetry));
    }
    /* WAL: a reader never blocks the writer, which is what lets a prompt read run beside a save. The pragmas are
       fixed values of the one file, not settings. */
    if (!pragma(db, "PRAGMA journal_mode=WAL") || !pragma(db, "PRAGMA foreign_keys=ON")) {
        const std::string message = sqlite3_errmsg(db);
        sqlite3_close(db);
        return std::unexpected(startup_failure(core::ErrorCode::storage_unavailable,
                                               fmt::format("cannot configure '{}': {}", file, message), telemetry));
    }
    sqlite3_busy_timeout(db, 5000);

    if (auto migrated = migrate(db); !migrated) {
        sqlite3_close(db);
        const auto& error = migrated.error();
        return std::unexpected(startup_failure(error.code, error.message, telemetry));
    }
    tel::Info("storage: conversation database ready path={} schema={}", file, migrations().size());
    return std::make_shared<SqliteMemoryStore>(db, std::move(telemetry));
}

} // namespace aw::smlq_sfw::infra::storage
