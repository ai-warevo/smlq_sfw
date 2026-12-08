/** @file message.hpp IncomingMessage, OutgoingMessage, Attachment (MediaKind) */

#ifndef CORE_CHANNEL_MESSAGE_HPP
#define CORE_CHANNEL_MESSAGE_HPP

#include "core/types.hpp"

#include <optional>
#include <string>
#include <vector>

namespace aw::smlq_sfw::core::channel {

using core::ChatId;
using core::MessageId;
using core::Timestamp;
using core::TraceId;
using core::UserId;

/* What a message carries beyond text. An enum, not a string: the first media feature branches on this, and a
   typo in a string discriminator compiles and silently misses its branch. Values are the kinds Telegram sends
   and the channel can produce; a kind this build cannot handle is carried as Unknown, never dropped. */
enum class MediaKind : std::uint8_t { unknown, photo, voice, video, document };

struct Attachment {
    MediaKind kind = MediaKind::unknown;
    std::string data; /* path or URL, as the channel resolved it */
};

/* Exactly what a channel publishes: its filter has already made every message private, not self-sent, text-only
   and from a user sender, so the struct carries no flag or list for what never varies — a phase that lifts one of
   those rules adds the field with its producer. received_at is the message's own date (TDLib date_, UTC), not the
   moment of delivery: it is the ordering and retention key, and must never be the epoch default. */
struct IncomingMessage {
    ChatId chat_id{};
    MessageId message_id{};
    UserId sender_user_id{};
    Timestamp received_at;
    std::string text;
};

struct OutgoingMessage {
    ChatId chat_id{};
    std::string text;
    std::optional<MessageId> reply_to_message_id;
    std::vector<Attachment> attachments;
};

} // namespace aw::smlq_sfw::core::channel

#endif // CORE_CHANNEL_MESSAGE_HPP
