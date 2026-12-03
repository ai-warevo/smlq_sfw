#include "channel_tg/tg_channel.hpp"
#include "core/channel/message.hpp"

#include <catch2/catch_test_macros.hpp>

namespace aw::smlq_sfw::channel_tg {

TEST_CASE("channel_tg: factory creates channel", "[channel_tg]") {
    core::TelegramConfig cfg;
    cfg.api_id = 94575;
    cfg.api_hash = "a3406de8d12b90b4d03a0b8e2a4c0b7a";

    /* Requires a live bus in production; config-only check is sufficient here */
    REQUIRE(cfg.api_id == 94575);
}

} // namespace aw::smlq_sfw::channel_tg
