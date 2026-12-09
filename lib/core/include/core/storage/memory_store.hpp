/** @file memory_store.hpp IMemoryStore, MemoryMessage, MessageDirection, SearchHit — the durable conversation contract */

#ifndef CORE_STORAGE_MEMORY_STORE_HPP
#define CORE_STORAGE_MEMORY_STORE_HPP

/* The conversation as a query on an injected interface: Brain asks for the newest messages of a chat, or for the
   older ones similar to a query, and gets them or an Error. It never sees SQL, a connection or a schema, so the
   SQLite implementation stays behind the seam and the PostgreSQL migration remains a later change of one module. The
   app's MemoryWriter is the writer: every accepted message and every delivered reply arrives here through the bus,
   not through Brain, and its embedding follows in a second call. */

#include "core/error.hpp"
#include "core/types.hpp"

#include <aw/tpl/threading/tasks/task.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <string>
#include <vector>

namespace aw::smlq_sfw::core {

/* Which way a stored message went. The prompt builder maps it to the chat role: incoming is the other person,
   outgoing is the bot. */
enum class MessageDirection : std::uint8_t { incoming, outgoing };

/* One stored turn. `created_at` is the message's own date (Telegram's `date_`, UTC), not the moment it was written:
   it is the ordering and retention key. `source` is "live" for a message the bot saw and "imported" for a Telegram
   JSON export (History import); the store writes it and reads it back unchanged. */
struct MemoryMessage {
    ChatId chat_id{};
    MessageId message_id{};
    UserId sender_user_id{};
    MessageDirection direction = MessageDirection::incoming;
    std::string text;
    Timestamp created_at;
    std::string source{"live"};
};

/* One result of a semantic search: the stored turn and its cosine similarity to the query, 1.0 for identical
   directions. Best score first, as the store returns them. */
struct SearchHit {
    MemoryMessage message;
    float score = 0.0F;
};

/* A semantic search never scans the whole conversation: it ranks the newest kSearchCandidates messages of one chat
   that carry an embedding of the query's model and dimension, and returns the best kSearchHits of them. Both are
   contract numbers, pinned by docs/MEMORY.md and storage_test.cpp. */
inline constexpr std::size_t kSearchCandidates = 32;
inline constexpr std::size_t kSearchHits = 8;

/* The durable conversation, independent of the database behind it. Every method can fail — the store is I/O — and
   returns `std::expected` with a stable `core::ErrorCode`, logged before it is returned. */
class IMemoryStore {
public:
    virtual ~IMemoryStore() = default;

    /* Stores one message, idempotent by (chat_id, message_id): a redelivery after a restart succeeds and keeps the
       one row. A write that fails is the caller's to log-and-continue; it never blocks a reply. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<void, Error>> save(TraceId trace_id,
                                                                                           MemoryMessage message) = 0;

    /* Attaches an embedding to an already stored message, keyed by its row. Called after `save` committed, so a
       failed embedding never rolls the message back; a message that is no longer there is a silent no-op. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<void, Error>>
    save_embedding(TraceId trace_id, ChatId chat_id, MessageId message_id, std::string model,
                   std::vector<float> vector) = 0;

    /* The newest `limit` messages of one chat, newest first. The caller reverses what it needs in chronological
       order; the query is the index's own order. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<std::vector<MemoryMessage>, Error>>
    recent(TraceId trace_id, ChatId chat_id, std::size_t limit) = 0;

    /* The best `limit` stored messages of one chat by cosine similarity to `query`, over the newest
       kSearchCandidates embedded rows only. A row whose model or dimension differs from the query's is skipped,
       never compared. `limit` beyond the candidate window returns at most what the window holds. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<std::vector<SearchHit>, Error>>
    similar_messages(TraceId trace_id, ChatId chat_id, std::string model, std::vector<float> query,
                     std::size_t limit) = 0;

    /* Deletes every stored message dated before `cutoff` and returns how many rows went. Retention's only
       destructive call; it runs nightly on the app's schedule, and the embeddings cascade with their rows. */
    [[nodiscard]] virtual aw::tpl::threading::tasks::Task<std::expected<std::size_t, Error>>
    remove_older_than(TraceId trace_id, Timestamp cutoff) = 0;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_STORAGE_MEMORY_STORE_HPP
