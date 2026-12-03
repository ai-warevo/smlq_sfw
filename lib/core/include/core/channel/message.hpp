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

struct Attachment {
    std::string kind; // "photo", "voice", "video", ...
    std::string data; // path or URL
};

struct IncomingMessage {
    ChatId chat_id{};
    MessageId message_id{};
    UserId sender_user_id{};
    Timestamp received_at;
    std::string text;
    std::vector<Attachment> attachments;
    bool is_private_chat{};
    bool is_self{};
};

struct OutgoingMessage {
    ChatId chat_id{};
    std::string text;
    std::optional<MessageId> reply_to_message_id;
    std::vector<Attachment> attachments;
};

} // namespace aw::smlq_sfw::core::channel

#endif // CORE_CHANNEL_MESSAGE_HPP
