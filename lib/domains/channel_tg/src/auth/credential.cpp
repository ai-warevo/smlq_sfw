/** @file credential.cpp The log's name for each credential — by kind, never by value */

#include "auth/credential.hpp"

namespace aw::smlq_sfw::channel_tg {

const char* credential_name(AuthCredential kind) noexcept {
    return kind == AuthCredential::code ? "login code" : "2FA password";
}

} // namespace aw::smlq_sfw::channel_tg
