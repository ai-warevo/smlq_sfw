/** @file 001_conversation_messages.hpp Memory's step: the durable conversation, deduplicated by its Telegram ids */

#ifndef STORAGE_MIGRATIONS_001_CONVERSATION_MESSAGES_HPP
#define STORAGE_MIGRATIONS_001_CONVERSATION_MESSAGES_HPP

#include "migrations/migration.hpp"

namespace aw::smlq_sfw::infra::storage::migrations {

/* `created_at` is the message's own date as storage_time writes it, the ordering and retention key; `source` is 'live'
   for this phase, 'imported' once History import exists. The unique key is what makes a redelivered message
   idempotent. */
inline constexpr Migration kConversationMessages{
    .name = "conversation_messages",
    .up = R"sql(
CREATE TABLE conversation_messages (
  id INTEGER PRIMARY KEY,
  chat_id INTEGER NOT NULL,
  message_id INTEGER NOT NULL,
  sender_user_id INTEGER NOT NULL,
  direction TEXT NOT NULL CHECK (direction IN ('in','out')),
  text TEXT NOT NULL,
  created_at TEXT NOT NULL,
  source TEXT NOT NULL DEFAULT 'live',
  UNIQUE(chat_id, message_id)
);
CREATE INDEX conversation_messages_chat_time
  ON conversation_messages(chat_id, created_at DESC);
)sql",
    .down = R"sql(
DROP TABLE conversation_messages;
)sql",
};

} // namespace aw::smlq_sfw::infra::storage::migrations

#endif // STORAGE_MIGRATIONS_001_CONVERSATION_MESSAGES_HPP
