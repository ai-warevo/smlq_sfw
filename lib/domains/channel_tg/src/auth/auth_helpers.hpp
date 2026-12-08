/** @file auth_helpers.hpp Pure translations between TDLib's vocabulary and the channel's, used by the login: the
    retryable credential errors, the tg://login link, the proxy object, connection state names, chat and sender
    kinds. */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_AUTH_HELPERS_HPP
#define CHANNEL_TG_SRC_AUTH_HELPERS_HPP

#include "inbound/roster.hpp"

#include "core/config.hpp"

#include <td/telegram/td_api.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::channel_tg {

/* Whether the operator can fix a rejected credential by retyping it (a flood wait included), rather than needing a
   restart. */
bool is_retryable_auth_error(const td::td_api::error& err);

/* Whether `link` is exactly a well-formed Telegram QR login link. */
bool is_valid_tg_login_link(std::string_view link);

/* The configured proxy as TDLib's object. Takes the parsed value by value and moves its fields in: the secret and
   the credentials are handed over, not copied into a second owner. */
td::td_api::object_ptr<td::td_api::proxy> make_td_proxy(core::ProxyConfig proxy);

/* TDLib's connection state by name, for the log. */
std::string_view connection_state_name(const td::td_api::ConnectionState& state);

/* The chat kind TDLib reported, in the roster's words. */
ChatKind chat_kind_of(const td::td_api::ChatType& type);

/* The sender kind TDLib reported, in the roster's words. */
SenderKind sender_kind_of(const td::td_api::UserType& type);

/* Whether a connection state id means the socket to Telegram is established. */
bool connection_is_established(std::int32_t state_id);

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_AUTH_HELPERS_HPP
