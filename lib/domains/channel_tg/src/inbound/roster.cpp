/** @file roster.cpp What TDLib said about who is who: chat and sender kinds, the allowlist with the husband
    pinned, own id — never logging */

#include "inbound/roster.hpp"

namespace aw::smlq_sfw::channel_tg {

std::string_view kind_name(ChatKind kind) {
    switch (kind) {
    case ChatKind::private_chat:
        return "private";
    case ChatKind::basic_group:
        return "basicGroup";
    case ChatKind::supergroup:
        return "supergroup";
    case ChatKind::secret:
        return "secret";
    default:
        return "unknown";
    }
}

std::string_view kind_name(SenderKind kind) {
    switch (kind) {
    case SenderKind::regular:
        return "regular";
    case SenderKind::bot:
        return "bot";
    case SenderKind::deleted:
        return "deleted";
    default:
        return "unknown";
    }
}

Roster::Roster(const core::TelegramConfig& config)
    : husband_user_id_(config.husband_user_id) {
    if (husband_user_id_ != 0) contact_user_ids_.insert(husband_user_id_);
}

void Roster::remember_chat(core::ChatId chat_id, ChatKind kind) {
    chat_kinds_[chat_id] = kind;
}

std::optional<ChatKind> Roster::chat_kind(core::ChatId chat_id) const {
    const auto it = chat_kinds_.find(chat_id);
    if (it == chat_kinds_.end()) return std::nullopt;
    return it->second;
}

void Roster::remember_user(core::UserId user_id, SenderKind kind) {
    user_kinds_[user_id] = kind;
}

std::optional<SenderKind> Roster::sender_kind(core::UserId user_id) const {
    const auto it = user_kinds_.find(user_id);
    if (it == user_kinds_.end()) return std::nullopt;
    return it->second;
}

Roster::ContactChange Roster::apply_contact(core::UserId user_id, bool is_contact) {
    if (user_id == husband_user_id_) return ContactChange::none;
    if (is_contact) {
        return contact_user_ids_.insert(user_id).second ? ContactChange::added : ContactChange::none;
    }
    return contact_user_ids_.erase(user_id) > 0 ? ContactChange::removed : ContactChange::none;
}

void Roster::rebuild_contacts(const std::vector<core::UserId>& user_ids) {
    contact_user_ids_.clear();
    if (husband_user_id_ != 0) contact_user_ids_.insert(husband_user_id_);
    contact_user_ids_.insert(user_ids.begin(), user_ids.end());
}

bool Roster::is_admitted(core::UserId user_id) const {
    return contact_user_ids_.contains(user_id);
}

bool Roster::is_husband(core::UserId user_id) const {
    return user_id != 0 && user_id == husband_user_id_;
}

std::size_t Roster::allowlist_size() const {
    return contact_user_ids_.size();
}

void Roster::set_self(core::UserId user_id) {
    self_user_id_ = user_id;
}

core::UserId Roster::self() const {
    return self_user_id_;
}

} // namespace aw::smlq_sfw::channel_tg
