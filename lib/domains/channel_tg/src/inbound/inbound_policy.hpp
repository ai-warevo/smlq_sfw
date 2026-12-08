/** @file inbound_policy.hpp decide(): the first failing inbound check as a DropReason, over facts the channel
    gathers — never logging */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_INBOUND_POLICY_HPP
#define CHANNEL_TG_SRC_INBOUND_POLICY_HPP

#include "inbound/roster.hpp"

#include <cstdint>
#include <optional>

namespace aw::smlq_sfw::channel_tg {

/* Backlog tolerance in seconds: date_ is cut to whole seconds, so a message sent within the start-up second can carry
   the boundary itself and still be fresh under `<`. Nothing wider — wider slack would answer the last seconds of the
   backlog. */
inline constexpr std::int64_t kBacklogToleranceSec = 0;

/* Everything the inbound decision needs about one message, as the channel read it off the td_api message, the roster
   and the dedup cache. Values only: the policy never sees TDLib, the clock or the channel. */
struct InboundFacts {
    bool is_outgoing;
    /* Sent by the account itself from another session; false when the sender is not a user. */
    bool is_self;
    std::optional<ChatKind> chat_kind;
    /* The sender is a user (messageSenderUser), not a chat; the sender facts below are false or empty otherwise. */
    bool user_sender;
    std::optional<SenderKind> sender_kind;
    bool admitted;
    bool has_text;
    /* Empty until the session was ready: there is nothing to date the message against. */
    std::optional<std::int64_t> backlog_boundary;
    std::int64_t date;
    bool duplicate;
};

/* Why an inbound message is not answered — RULE-CHAT-01…10, listed in the order the filter checks them. */
enum class DropReason : std::uint8_t {
    outgoing,
    self_sent,
    chat_unknown,
    not_private,
    non_user_sender,
    sender_unknown,
    not_regular,
    not_admitted,
    non_text,
    before_ready,
    backlog,
    duplicate
};

/* The first check the facts fail, or empty for a message to answer. The order is the contract (DOMAIN_RULES), and so
   is the strict backlog comparison: a message dated at the boundary less the tolerance is fresh, one second older is
   backlog. Decides, never logs — the channel owns every line. */
[[nodiscard]] std::optional<DropReason> decide(const InboundFacts& facts);

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_INBOUND_POLICY_HPP
