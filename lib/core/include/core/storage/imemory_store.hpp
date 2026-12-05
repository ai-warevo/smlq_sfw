#ifndef CORE_STORAGE_IMEMORY_STORE_HPP
#define CORE_STORAGE_IMEMORY_STORE_HPP

#include "core/types.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace aw::smlq_sfw::core::storage {

/* Which way a stored message travelled, relative to the account. */
enum class MessageDirection : std::uint8_t { in, out };

struct ConversationMessage {
    ChatId chat_id;
    MessageId message_id;
    UserId sender_user_id;
    MessageDirection direction = MessageDirection::in;
    std::string text;
    Timestamp created_at;
};

struct Fact {
    ChatId chat_id;
    std::string key;
    std::string value;
    float confidence;
    Timestamp updated_at;
};

class IMemoryStore {
public:
    virtual ~IMemoryStore() = default;

    /* TODO (Beta 1): expand with SQLite WAL implementation; migrate to pgvector when scaling trigger is met
    virtual Task<void> store_message(const ConversationMessage& msg) = 0;
    virtual Task<std::vector<ConversationMessage>> get_recent(ChatId chat_id, int limit) = 0;
    virtual Task<std::vector<Fact>> get_facts(ChatId chat_id) = 0; */
};

} // namespace aw::smlq_sfw::core::storage

#endif // CORE_STORAGE_IMEMORY_STORE_HPP
