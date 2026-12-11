/** @file app_channel.hpp run(argv, ChannelFactory) — the CLI bootstrap with the channel selected by the caller */

#ifndef APP_APP_CHANNEL_HPP
#define APP_APP_CHANNEL_HPP

#include "app/runtime.hpp"

#include <span>

namespace aw::smlq_sfw::app {

/* The same bootstrap as app::run, with the channel supplied by the caller: the e2e test binary passes its scripted
   channel, so the real config, logger, runtime, telemetry and shutdown run with no Telegram account. Kept beside
   `app.hpp` so the production header carries no `runtime.hpp` include and its storage seam. */
int run(std::span<char*> argv, ChannelFactory channel_factory);

} // namespace aw::smlq_sfw::app

#endif // APP_APP_CHANNEL_HPP
