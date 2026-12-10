/** @file memory.hpp MediaTextEvent — the normalized text of a media message, for the store */

#ifndef CORE_EVENTS_MEMORY_HPP
#define CORE_EVENTS_MEMORY_HPP

/* An event, not a command: a feature that reads a voice note or a photo has produced its text, and every consumer
   may take it. The store is the one that does today, but the publisher names no consumer — the transcript is a fact
   about the conversation, not an instruction to write it down. */

#include "core/events/envelope.hpp"
#include "core/storage/memory_store.hpp"
#include "core/types.hpp"

#include <string>

namespace aw::smlq_sfw::core::events {

/* One media message's text, ready to be stored and embedded: the transcript of a voice note, the description of a
   photo. `kind` is how the message arrived, so the stored row keeps its provenance and a prompt renders it as spoken
   or seen rather than typed. The event is published before the prompt is built, and it carries everything the row
   needs — the sender and the message's own date — because it may reach the writer before the message subscription
   does: the two are unordered. */
struct MediaTextEvent {
    TraceId trace_id;
    ChatId chat_id{};
    MessageId message_id{};
    UserId sender_user_id{};
    Timestamp received_at;
    MessageKind kind = MessageKind::text;
    std::string text;
};
static_assert(events::HasTraceFirst<MediaTextEvent>);

} // namespace aw::smlq_sfw::core::events

#endif // CORE_EVENTS_MEMORY_HPP
