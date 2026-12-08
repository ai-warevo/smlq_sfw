/** @file tg_channel.hpp create_channel — the only public header, and it is TDLib-free */

#ifndef CHANNEL_TG_TG_CHANNEL_HPP
#define CHANNEL_TG_TG_CHANNEL_HPP

#include "core/channel/ichannel.hpp"
#include "core/config.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <aw/tobus/event_bus.hpp>

#include <memory>

namespace aw::smlq_sfw::channel_tg {

/** Creates a TgChannel backed by TDLib. It is a full bus participant: start() subscribes it to SendMessageCommand
 *  and SendTypingCommand, and it publishes MessageReceivedEvent and ChannelErrorEvent. `telemetry` receives auth
 *  state and message counters; the composition root passes the real object (a plain core::ITelemetry is the no-op). */
std::unique_ptr<aw::smlq_sfw::core::channel::IChannel>
create_channel(std::shared_ptr<aw::tobus::IEventBus> bus, const aw::smlq_sfw::core::TelegramConfig& config,
               std::shared_ptr<aw::smlq_sfw::core::ITelemetry> telemetry);

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_TG_CHANNEL_HPP
