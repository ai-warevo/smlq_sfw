/** @file memory_store_factory.hpp create_memory_store — the SQLite IMemoryStore behind one file */

#ifndef STORAGE_MEMORY_STORE_FACTORY_HPP
#define STORAGE_MEMORY_STORE_FACTORY_HPP

#include "core/storage/memory_store.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <expected>
#include <memory>
#include <string_view>

namespace aw::smlq_sfw::infra::storage {

/* Opens (creating and migrating) the one database file and returns the store. The parent directory is created
   owner-only, because the file holds the conversation in clear text. A database from a newer build, or a path that
   cannot be opened, is a startup error the composition root refuses to run with; the failure is logged here. */
[[nodiscard]] std::expected<std::shared_ptr<core::IMemoryStore>, core::Error>
create_memory_store(std::string_view db_path, std::shared_ptr<core::ITelemetry> telemetry);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_MEMORY_STORE_FACTORY_HPP
