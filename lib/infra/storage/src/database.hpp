/** @file database.hpp open_database — the pragmas and the migrations every connection to the store's file is opened with */

#ifndef STORAGE_DATABASE_HPP
#define STORAGE_DATABASE_HPP

#include "core/error.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <sqlite3.h>

#include <expected>
#include <string_view>

namespace aw::smlq_sfw::infra::storage {

/* Opens (creating and migrating) the database file the store lives in: the owner-only parent directory, WAL and
   foreign keys, a 5 s busy timeout, then every migration this build knows. The caller owns the returned connection
   and closes it. A failure is `storage_unavailable` or `memory_schema_error`, logged here and counted as a schema
   refusal, so neither the store's factory nor the importer's repeats that reporting. Two connections on one file are
   ordinary: WAL lets one read beside the other, and only a writer transaction takes the file. */
[[nodiscard]] std::expected<sqlite3*, core::Error> open_database(std::string_view db_path, core::ITelemetry& telemetry);

} // namespace aw::smlq_sfw::infra::storage

#endif // STORAGE_DATABASE_HPP
