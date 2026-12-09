/** @file database.cpp open_database: the owner-only directory, the connection's pragmas and the migrations, with the
    one startup failure line and the schema refusal every opener reports the same way */

#include "database.hpp"

#include "migrator.hpp"

#include "platform/private_dir.hpp"
#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <filesystem>
#include <string>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::infra::storage {

namespace {

core::Error startup_failure(core::ErrorCode code, std::string message, core::ITelemetry& telemetry) {
    const core::Error error{code, std::move(message)};
    tel::Error("storage: {} code={} ({})", error.message, static_cast<int>(code), error.code_name());
    telemetry.sqlite_error(core::SqliteErrorKind::schema);
    return error;
}

bool pragma(sqlite3* db, const char* statement) {
    return sqlite3_exec(db, statement, nullptr, nullptr, nullptr) == SQLITE_OK;
}

} // namespace

std::expected<sqlite3*, core::Error> open_database(std::string_view db_path, core::ITelemetry& telemetry) {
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
    return db;
}

} // namespace aw::smlq_sfw::infra::storage
