#ifndef APP_APP_HPP
#define APP_APP_HPP

#include "core/channel/ichannel.hpp"
#include "core/config.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <aw/tobus/event_bus.hpp>

#include <functional>
#include <memory>
#include <span>

namespace aw::smlq_sfw::app {

class StopSource {
public:
    virtual ~StopSource() = default;
    [[nodiscard]] virtual bool stop_requested() const noexcept = 0;
    virtual void request_stop() noexcept = 0;
    virtual void brain_stopped() noexcept {}
    [[nodiscard]] virtual int signal_number() const noexcept { return 0; }
};

using ChannelFactory = std::function<std::unique_ptr<core::channel::IChannel>(
    std::shared_ptr<aw::tobus::IEventBus>, const core::TelegramConfig&, std::shared_ptr<core::ITelemetry>)>;

/* Runs the configured application graph. The caller owns the stop source and channel factory. */
int run_configured(const core::Config& config, ChannelFactory channel_factory, StopSource& stop_source);

/* Production signal adapter; exposed so the bounded signal test can use the same path with a fake channel. */
int run_with_signals(const core::Config& config, ChannelFactory channel_factory);

int run(int argc, std::span<char*> argv);
} // namespace aw::smlq_sfw::app

#endif // APP_APP_HPP
