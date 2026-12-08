/** @file outbound_policy.cpp validate_outbound: empty text, attachments, authorization — decides, never logs */

#include "outbound/outbound_policy.hpp"

namespace aw::smlq_sfw::channel_tg {

std::optional<SendRejection> validate_outbound(const core::channel::OutgoingMessage& message, bool authorized) {
    if (message.text.empty()) return SendRejection::empty_text;
    if (!message.attachments.empty()) return SendRejection::attachments;
    if (!authorized) return SendRejection::not_authorized;
    return std::nullopt;
}

} // namespace aw::smlq_sfw::channel_tg
