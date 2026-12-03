#ifndef STORAGE_SQLITE_MEMORY_STORE_HPP
#define STORAGE_SQLITE_MEMORY_STORE_HPP

#include "core/storage/imemory_store.hpp"

namespace aw::smlq_sfw::storage {

/* SQLite WAL with busy_timeout; migrate to pgvector when scaling trigger is met (decision 8) */
class SqliteMemoryStore : public core::storage::IMemoryStore {
public:
    /* TODO (Beta 1): implement via SQLite WAL, enforce unique (chat_id, message_id) */
};

} // namespace aw::smlq_sfw::storage

#endif // STORAGE_SQLITE_MEMORY_STORE_HPP
