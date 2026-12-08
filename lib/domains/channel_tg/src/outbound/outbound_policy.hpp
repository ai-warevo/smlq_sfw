/** @file outbound_policy.hpp validate_outbound: empty text, attachments, authorization — decides, never logs */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_OUTBOUND_POLICY_HPP
#define CHANNEL_TG_SRC_OUTBOUND_POLICY_HPP

#include "core/channel/message.hpp"

#include <cstdint>
#include <optional>

namespace aw::smlq_sfw::channel_tg {

/* Why TgChannel refused an outbound command before it reached TDLib. The channel logs and counts by this value:
   the policy decides, never reports. */
enum class SendRejection : std::uint8_t { empty_text, attachments, not_authorized };

/* The three checks send() makes before anything else, in the order it makes them. Pure: no logger, clock, bus or
   TDLib — the wording of the refusal is the channel's, so a log line never moves away from its log call. */
[[nodiscard]] std::optional<SendRejection> validate_outbound(const core::channel::OutgoingMessage& message,
                                                             bool authorized);

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_OUTBOUND_POLICY_HPP
