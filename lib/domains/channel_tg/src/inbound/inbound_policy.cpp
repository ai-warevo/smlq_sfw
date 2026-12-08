/** @file inbound_policy.cpp decide(): the first failing inbound check as a DropReason, over facts the channel
    gathers — never logging */

#include "inbound/inbound_policy.hpp"

namespace aw::smlq_sfw::channel_tg {

std::optional<DropReason> decide(const InboundFacts& facts) {
    /* Our own messages echo back as updateNewMessage; one from another TDLib session or device is still the account
       itself talking, not somebody to answer. */
    if (facts.is_outgoing) return DropReason::outgoing;
    if (facts.is_self) return DropReason::self_sent;

    /* A chat is what TDLib said it is in updateNewChat, which it guarantees to send before the chat id appears in
       any message; a chat it has not named is dropped, never guessed at from the id. Only a private chat is
       answered: a reply in a group or a channel is a broadcast, and a secret chat is not Alpha 1's scope. */
    if (!facts.chat_kind) return DropReason::chat_unknown;
    if (*facts.chat_kind != ChatKind::private_chat) return DropReason::not_private;

    /* Default-deny: only a user sender that is the husband or a loaded contact passes. The husband is in the set
       from construction, so the filter is never open while contacts load. */
    if (!facts.user_sender) return DropReason::non_user_sender;
    /* A bot or a deleted account is never answered, allowlist or not: a bot that is a contact would answer every
       reply with a message of its own, and the loop would never end. Like the chat, a sender TDLib has not named in
       updateUser is dropped rather than assumed to be a person — the same guarantee covers it. */
    if (!facts.sender_kind) return DropReason::sender_unknown;
    if (*facts.sender_kind != SenderKind::regular) return DropReason::not_regular;
    if (!facts.admitted) return DropReason::not_admitted;

    /* Service messages carry no messageText content. */
    if (!facts.has_text) return DropReason::non_text;

    /* Startup backlog, in Telegram's own seconds. The boundary is cut when the session becomes ready; a message that
       arrives before that is backlog by definition — TDLib delivers none before ready, so this is the filter's own
       decision, not an error. A message dated at the boundary itself is fresh: the comparison is strict. */
    if (!facts.backlog_boundary) return DropReason::before_ready;
    if (facts.date < *facts.backlog_boundary - kBacklogToleranceSec) return DropReason::backlog;

    if (facts.duplicate) return DropReason::duplicate;
    return std::nullopt;
}

} // namespace aw::smlq_sfw::channel_tg
