/** @file credential.hpp The login credential: which secret TDLib waits for, the provider seam the console fills, and
    the name the log may use */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_CREDENTIAL_HPP
#define CHANNEL_TG_SRC_CREDENTIAL_HPP

#include "platform/secret_string.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <stop_token>

namespace aw::smlq_sfw::channel_tg {

/* Which secret TDLib is waiting for; the channel itself never touches the console. */
enum class AuthCredential : std::uint8_t { code, password };

/* The credential as the log may name it: by kind, never by value. */
[[nodiscard]] const char* credential_name(AuthCredential kind) noexcept;

/** Asks the operator for a credential. Returns the answer as a whole line in a container the caller owns and that
 *  wipes its bytes when destroyed, or std::nullopt when no console is available (no stdin, EOF) or `stop` was
 *  requested. Must return promptly once `stop` requests it: TgChannel::stop() joins the thread that is blocked in this
 *  call. The value is never logged by the caller. */
using auth_input_fn = std::function<std::optional<platform::SecretString>(AuthCredential, std::stop_token)>;

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_CREDENTIAL_HPP
