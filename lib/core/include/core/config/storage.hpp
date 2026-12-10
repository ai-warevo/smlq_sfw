/** @file storage.hpp StorageConfig — the conversation database and retention */

#ifndef CORE_CONFIG_STORAGE_HPP
#define CORE_CONFIG_STORAGE_HPP

#include <string>

namespace aw::smlq_sfw::core {

struct StorageConfig {
    /* The one SQLite file: `db_data/state.sqlite3` in Compose, mounted at /var/lib/smlq/db. Its parent directory is
       created owner-only; the file holds the conversation in clear text, so it stays inside that directory. */
    std::string path = "/var/lib/smlq/db/state.sqlite3";
    /* Raw messages kept, by their own Telegram date. The nightly cleanup deletes what is older. Facts, embeddings
       and later tables have their own retention. */
    int retention_days = 365;
    /* How long the debug journal's metadata rows are kept. A trace is only useful while the turn is being debugged,
       so it is shorter than the conversation's retention by default; the same nightly cleanup deletes what is older. */
    int trace_retention_days = 7;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_STORAGE_HPP
