/** @file auth_helpers.cpp TDLib's answers to a mistyped credential, its connection states, the chat and sender
    kinds, the proxy object and the tg://login link — pure functions over td_api objects, no channel state. */

#include "auth/auth_helpers.hpp"

#include "core/config.hpp"

#include <ctre.hpp>

#include <string>
#include <utility>

namespace td_api = td::td_api;

namespace aw::smlq_sfw::channel_tg {

/* Telegram's answers to a mistyped credential, plus a flood wait, which only means the operator has to let the
   prompt sit until the cooldown in the log has passed. An expired code or anything else needs a restart, not a
   retyping. */
bool is_retryable_auth_error(const td_api::error& err) {
    return err.code_ == 429 || err.message_ == "PHONE_CODE_INVALID" || err.message_ == "PASSWORD_HASH_INVALID";
}

/* Exact match for ^tg://login\?token=[A-Za-z0-9_-]+$ (ctre::match is a full match). The link is network input that
   ends up in another program's argument vector, so the token is the only part allowed to vary and only in base64url.
   The dash is escaped because ctre, unlike PCRE, rejects a bare "-" right before "]" at compile time. */
bool is_valid_tg_login_link(std::string_view link) {
    return static_cast<bool>(ctre::match<R"(tg://login\?token=[A-Za-z0-9_\-]+)">(link));
}

/* The configured proxy as TDLib wants it. core validated the link's shape; TDLib validates what it means (the
   secret's bytes, the server name) when it answers addProxy. TDLib's constructors take `string const&`, so its
   objects are filled by moving the fields in: the secret and the credentials keep one owner until TDLib's object
   exists, and the by-value ProxyConfig leaves nothing behind to wipe. */
td_api::object_ptr<td_api::proxy> make_td_proxy(core::ProxyConfig proxy) {
    td_api::object_ptr<td_api::ProxyType> type;
    if (proxy.kind == core::ProxyConfig::Kind::mtproto) {
        auto mtproto = td_api::make_object<td_api::proxyTypeMtproto>();
        mtproto->secret_ = std::move(proxy.secret);
        type = std::move(mtproto);
    } else {
        auto socks5 = td_api::make_object<td_api::proxyTypeSocks5>();
        socks5->username_ = std::move(proxy.username);
        socks5->password_ = std::move(proxy.password);
        type = std::move(socks5);
    }
    auto result = td_api::make_object<td_api::proxy>();
    result->server_ = std::move(proxy.server);
    result->port_ = proxy.port;
    result->type_ = std::move(type);
    return result;
}

/* TDLib's connection state for the log: the five states of connectionState, by name. */
std::string_view connection_state_name(const td_api::ConnectionState& state) {
    switch (state.get_id()) {
    case td_api::connectionStateWaitingForNetwork::ID:
        return "waitingForNetwork";
    case td_api::connectionStateConnectingToProxy::ID:
        return "connectingToProxy";
    case td_api::connectionStateConnecting::ID:
        return "connecting";
    case td_api::connectionStateUpdating::ID:
        return "updating";
    case td_api::connectionStateReady::ID:
        return "ready";
    default:
        return "unknown";
    }
}

/* The td_api type TDLib gave a chat or a user, as the roster's kind: the one place the roster's vocabulary meets
   TDLib's, so the roster itself needs no TDLib header. Anything outside these switches is unknown, which the filter
   drops. */
ChatKind chat_kind_of(const td_api::ChatType& type) {
    switch (type.get_id()) {
    case td_api::chatTypePrivate::ID:
        return ChatKind::private_chat;
    case td_api::chatTypeBasicGroup::ID:
        return ChatKind::basic_group;
    case td_api::chatTypeSupergroup::ID:
        return ChatKind::supergroup;
    case td_api::chatTypeSecret::ID:
        return ChatKind::secret;
    default:
        return ChatKind::unknown;
    }
}

SenderKind sender_kind_of(const td_api::UserType& type) {
    switch (type.get_id()) {
    case td_api::userTypeRegular::ID:
        return SenderKind::regular;
    case td_api::userTypeBot::ID:
        return SenderKind::bot;
    case td_api::userTypeDeleted::ID:
        return SenderKind::deleted;
    default:
        return SenderKind::unknown;
    }
}

/* `ready` and `updating` both mean the socket to Telegram is established: updating is "connected, downloading
   the delta". Messages flow in both, and a healthy connection flips between them constantly. */
bool connection_is_established(std::int32_t state_id) {
    return state_id == td_api::connectionStateReady::ID || state_id == td_api::connectionStateUpdating::ID;
}

} // namespace aw::smlq_sfw::channel_tg
