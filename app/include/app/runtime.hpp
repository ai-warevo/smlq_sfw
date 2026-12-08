/** @file runtime.hpp run_configured / run_with_signals, StopSource, ChannelFactory, exit codes */

#ifndef APP_RUNTIME_HPP
#define APP_RUNTIME_HPP

#include "core/channel/ichannel.hpp"
#include "core/config.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <aw/tobus/event_bus.hpp>

#include <functional>
#include <memory>
#include <span>

namespace aw::smlq_sfw::app {

/* Exit codes of run_configured(), the README's "Exit codes" table: 0 a requested shutdown, 1 a configuration
   error (including a metrics_bind that cannot be bound), 2 the channel terminated on its own, 3 a start-up
   failure or an exception that escaped a handler. */
inline constexpr int kExitOk = 0;
inline constexpr int kExitConfig = 1;
inline constexpr int kExitChannelTerminated = 2;
inline constexpr int kExitFatal = 3;

/* How the host says "stop": a GUI's quit action, a TUI's key, a test's manual trigger. request_stop() is the
   only method called from the runtime's own threads; it must be safe to call from any thread. brain_stopped()
   is a hook the shutdown order exposes so a test can observe that the brain stops before the channel. */
class StopSource {
public:
    virtual ~StopSource() = default;
    [[nodiscard]] virtual bool stop_requested() const noexcept = 0;
    virtual void request_stop() noexcept = 0;
    virtual void brain_stopped() noexcept {}
    [[nodiscard]] virtual int signal_number() const noexcept { return 0; }
};

/* Builds the channel for the configured graph. Production passes channel_tg::create_channel; a test passes a
   fake. This is the one slot a different frontend may want to fill differently. */
using ChannelFactory = std::function<std::unique_ptr<core::channel::IChannel>(
    std::shared_ptr<aw::tobus::IEventBus>, const core::TelegramConfig&, std::shared_ptr<core::ITelemetry>)>;

/* Runs the configured application graph — bus, channel, brain, telemetry — until the host asks it to stop, a
   signal arrives, the channel dies, or start-up fails. Takes no argv and performs no process-level side effect
   beyond the logger's level: a CLI, a TUI, a GUI or a library host all call this with their own StopSource. The
   caller owns the stop source and the channel factory; both must outlive the call. The config is read, never
   modified: a host that keeps it wipes its secret strings with `app::wipe_config_secrets` when the run returns —
   `app::run` does, from a scope guard that covers the exception path too. Returns an exit code. */
int run_configured(const core::Config& config, ChannelFactory channel_factory, StopSource& stop_source);

/* The production signal adapter: SIGINT/SIGTERM set a flag the runtime observes, and a second signal during
   shutdown terminates the process as the default disposition would. Exposed so the bounded-signal test drives
   the same path with a fake channel. */
int run_with_signals(const core::Config& config, ChannelFactory channel_factory);

} // namespace aw::smlq_sfw::app

#endif // APP_RUNTIME_HPP
