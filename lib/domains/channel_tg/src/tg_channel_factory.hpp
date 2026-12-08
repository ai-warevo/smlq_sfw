/** @file tg_channel_factory.hpp Injected environment (QR renderer, console input, client, clock) + make_channel */

/* Private to channel_tg. Guards here are module-relative; see llvm-header-guard in .clang-tidy. */
#ifndef CHANNEL_TG_SRC_TG_CHANNEL_FACTORY_HPP
#define CHANNEL_TG_SRC_TG_CHANNEL_FACTORY_HPP

#include "td_client.hpp"

#include "core/channel/ichannel.hpp"
#include "core/config.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/trace_id.hpp"

#include <aw/tobus/event_bus.hpp>

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>

namespace aw::smlq_sfw::channel_tg {

/* Shows the tg://login link to the operator; returns the renderer's exit code, 0 meaning the QR was displayed. */
using qr_renderer_fn = std::function<int(const std::string&)>;

/* Which secret TDLib is waiting for; the channel itself never touches the console. */
enum class AuthCredential : std::uint8_t { code, password };

/* The credential as the log may name it: by kind, never by value. */
[[nodiscard]] const char* credential_name(AuthCredential kind) noexcept;

/** Asks the operator for a credential. Returns the answer as a whole line, or std::nullopt when no console is
 *  available (no stdin, EOF) or `stop` was requested. Must return promptly once `stop` requests it: TgChannel::stop()
 *  joins the thread that is blocked in this call. The value is never logged by the caller. */
using auth_input_fn = std::function<std::optional<std::string>(AuthCredential, std::stop_token)>;

/* The clock: it drives every rate-limit decision, the contacts back-off and the ten-minute expiry of the dedup
   cache. An empty function means the real steady clock. There is no wall-clock seam: the one wall-clock fact the
   channel needs — the startup backlog boundary — comes from Telegram's clock, the unix_time option TDLib
   reports, so a test feeds it as an update like any other and a host's clock skew cannot reach the filter. */
using steady_clock_fn = std::function<std::chrono::steady_clock::time_point()>;

/* Source of the trace id stamped on every accepted message. create_channel() passes core's random one; tests pass
   core's sequential one or their own. */
using trace_id_fn = std::function<aw::smlq_sfw::core::TraceId()>;

/* The budget of each bounded step of stop(): waiting for pending sends to settle, and waiting for TDLib to confirm
   close. A step that runs out of it logs at Error and shutdown goes on, so a stop() takes at most twice this.
   ponytail: a fixed value; make it a telegram.* setting only if an operator has to tune it against the container's
   stop timeout. Zero means do not wait at all, which is what the tests pass. */
inline constexpr std::chrono::milliseconds kShutdownStepTimeout{3000};

/** Builds the channel with every environment dependency injected and no defaults that decide one: create_channel()
 *  passes the production set, tests pass fakes. Nothing here reaches the console, the network or TDLib until
 *  start() is called. The shutdown steps are measured on the injected steady clock like every other deadline. */
std::unique_ptr<aw::smlq_sfw::core::channel::IChannel>
make_channel(std::shared_ptr<aw::tobus::IEventBus> bus, const aw::smlq_sfw::core::TelegramConfig& config,
             std::shared_ptr<aw::smlq_sfw::core::ITelemetry> telemetry, qr_renderer_fn qr_renderer,
             auth_input_fn auth_input, td_client_fn td_client, steady_clock_fn clock = {}, trace_id_fn trace_id = {},
             std::chrono::milliseconds shutdown_step_timeout = kShutdownStepTimeout);

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_TG_CHANNEL_FACTORY_HPP
