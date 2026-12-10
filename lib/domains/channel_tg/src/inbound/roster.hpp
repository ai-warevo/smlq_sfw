/** @file roster.hpp What TDLib said about who is who: chat and sender kinds, the allowlist with the husband
    pinned, own id — never logging */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_ROSTER_HPP
#define CHANNEL_TG_SRC_ROSTER_HPP

#include "core/config.hpp"
#include "core/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace aw::smlq_sfw::channel_tg {

/* What TDLib said a chat or a user is, in the channel's own words: the channel translates the td_api type into one
   of these, so the filter decides on a fact and never on an id's shape. */
enum class ChatKind : std::uint8_t { private_chat, basic_group, supergroup, secret, unknown };
enum class SenderKind : std::uint8_t { regular, bot, deleted, unknown };

/* The kinds by the log's names. */
[[nodiscard]] std::string_view kind_name(ChatKind kind);
[[nodiscard]] std::string_view kind_name(SenderKind kind);

/* Who may talk to the bot, behind RULE-ACCESS-01…05 and the kind facts of RULE-CHAT-03/04: the husband from
   construction plus the contacts TDLib named, rebuilt on every getContacts answer and kept current by
   updateUser.is_contact with the husband pinned; the kind of every chat and user updateNewChat / updateUser named;
   and the account's own id. Decides, never logs — the channel owns every line. Single-threaded by contract (the
   receive thread) and unbounded on purpose: each map mirrors what TDLib has named, and TDLib does not repeat
   itself, so an evicted entry would stay rejected for the rest of the session. */
class Roster {
public:
    /* What apply_contact() did, for the channel's Debug line. */
    enum class ContactChange : std::uint8_t { none, added, removed };

    /* The husband is admitted from construction, when configured: the filter is never open while contacts load. */
    explicit Roster(const core::TelegramConfig& config);

    /* The chat's kind from its latest updateNewChat; empty until TDLib named it. */
    void remember_chat(core::ChatId chat_id, ChatKind kind);
    [[nodiscard]] std::optional<ChatKind> chat_kind(core::ChatId chat_id) const;

    /* The sender's kind from its latest updateUser; empty until TDLib named it. */
    void remember_user(core::UserId user_id, SenderKind kind);
    [[nodiscard]] std::optional<SenderKind> sender_kind(core::UserId user_id) const;

    /* One user's is_contact, as updateUser reports it: added or removed, none when the set did not change. The
       husband is pinned — Telegram's opinion of him changes nothing. */
    ContactChange apply_contact(core::UserId user_id, bool is_contact);

    /* The allowlist rebuilt from a getContacts answer: nothing from the previous set survives, and the husband is
       back in whatever the answer says. */
    void rebuild_contacts(const std::vector<core::UserId>& user_ids);

    [[nodiscard]] bool is_admitted(core::UserId user_id) const;
    /* Whether this is the husband himself — the one sender whose voice note is transcribed (RULE-CHAT-13). False for
       every id while husband_user_id is 0, so nobody is an implicit owner. */
    [[nodiscard]] bool is_husband(core::UserId user_id) const;
    [[nodiscard]] std::size_t allowlist_size() const;

    /* The account's own id, from getMe; 0 until then. */
    void set_self(core::UserId user_id);
    [[nodiscard]] core::UserId self() const;

private:
    core::UserId husband_user_id_;
    std::unordered_set<core::UserId> contact_user_ids_;
    std::unordered_map<core::ChatId, ChatKind> chat_kinds_;
    std::unordered_map<core::UserId, SenderKind> user_kinds_;
    core::UserId self_user_id_ = 0;
};

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_ROSTER_HPP
