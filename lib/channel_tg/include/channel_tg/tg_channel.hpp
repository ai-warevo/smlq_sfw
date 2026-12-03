#ifndef CHANNEL_TG_TG_CHANNEL_HPP
#define CHANNEL_TG_TG_CHANNEL_HPP

#include "core/channel/ichannel.hpp"
#include "core/config.hpp"

#include <aw/tobus/event_bus.hpp>

#include <memory>

namespace aw::smlq_sfw::channel_tg {

/** Creates a TgChannel backed by TDLib. Publishes MessageReceivedEvent, subscribes to SendMessageCommand. */
std::unique_ptr<aw::smlq_sfw::core::channel::IChannel> create_channel(std::shared_ptr<aw::tobus::IEventBus> bus,
                                                                      const aw::smlq_sfw::core::TelegramConfig& config);

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_TG_CHANNEL_HPP
