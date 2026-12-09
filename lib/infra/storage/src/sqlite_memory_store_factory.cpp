/** @file sqlite_memory_store_factory.cpp create_memory_store: the database file's one opener, then the store over it */

#include "storage/memory_store_factory.hpp"

#include "database.hpp"
#include "migrator.hpp"
#include "sqlite_memory_store.hpp"

#include "telemetry/logger.hpp"

#include <string_view>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::infra::storage {

std::expected<std::shared_ptr<core::IMemoryStore>, core::Error>
create_memory_store(std::string_view db_path, std::shared_ptr<core::ITelemetry> telemetry) {
    auto db = open_database(db_path, *telemetry);
    if (!db) return std::unexpected(std::move(db.error()));
    tel::Info("storage: conversation database ready path={} schema={}", db_path, schema_version());
    return std::make_shared<SqliteMemoryStore>(*db, std::move(telemetry));
}

} // namespace aw::smlq_sfw::infra::storage
