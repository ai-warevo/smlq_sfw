/** @file deferred_turn_store.hpp create_deferred_turn_store — the deferred queue's SQLite factory */

#ifndef STORAGE_DEFERRED_TURN_STORE_HPP
#define STORAGE_DEFERRED_TURN_STORE_HPP

/* The queue shares the conversation's file and not its connection: `open_database` creates, migrates and checks the one
   file, and the store's own connection is what serialises its few statements. Brain takes the `core` interface, so
   this header is the composition root's only sight of the implementation. */

#include "core/error.hpp"
#include "core/storage/deferred_turn_store.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <expected>
#include <memory>
#include <string_view>

namespace aw::smlq_sfw::infra::storage {

/* Opens (creating and migrating) the database file and returns the queue over its own connection. A failure is the
   connection's own — `storage_unavailable` or `memory_schema_error` — logged here. */
[[nodiscard]] std::expected<std::shared_ptr<core::IDeferredTurnStore>, core::Error>
create_deferred_turn_store(std::string_view db_path, std::shared_ptr<core::ITelemetry> telemetry);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_DEFERRED_TURN_STORE_HPP
