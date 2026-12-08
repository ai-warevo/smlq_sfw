/** @file test_limiters.cpp Unit pins for the limiters: the outbound gate order, the 429 pause, the chat and
    ceiling buckets, the sender tiers and the 1,024-row chat map, each on a clock the case moves by assignment. No
    channel, bus or TDLib here — the integration cases in test_ratelimit.cpp drive the same code through the real
    send() and assert the log lines and the metrics. */

#include "limits/outbound_limiter.hpp"
#include "limits/sender_limiter.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace {

namespace ctg = aw::smlq_sfw::channel_tg;
using aw::smlq_sfw::core::ChatId;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::UserId;
using ctg::Refusal;
using std::chrono::milliseconds;
using std::chrono::seconds;

/* The units' clock: a case moves time instead of sleeping. */
struct Clock {
    std::chrono::steady_clock::time_point t;
    [[nodiscard]] std::chrono::steady_clock::time_point operator()() const { return t; }
};

} // namespace

TEST_CASE("outbound_limiter: the flood pause refuses first, costs no token; a chat over quota spares the ceiling",
          "[channel_tg][unit][RULE-RATE-05]") {
    Clock clock;
    TelegramConfig config;
    config.outbound_rate = {2.0, 1.0};
    config.message_rate = {1.0, 1.0};
    ctg::OutboundLimiter limiter(config, [&clock] { return clock.t; });

    REQUIRE(limiter.pause_for("Too Many Requests: retry after 5").applied == seconds{5});
    REQUIRE(limiter.allow(ChatId{7}) == Refusal{"flood-wait cooldown", milliseconds{5000}});
    REQUIRE(limiter.allow(std::nullopt) == Refusal{"flood-wait cooldown", milliseconds{5000}});

    clock.t += seconds{5};
    /* The pause cost neither bucket a token: the chat's single send and one of the ceiling's two are still there. */
    REQUIRE(limiter.allow(ChatId{7}) == std::nullopt);
    REQUIRE(limiter.allow(ChatId{7}) == Refusal{"chat quota", milliseconds{1001}});
    REQUIRE(limiter.allow(std::nullopt) == std::nullopt);
    REQUIRE(limiter.allow(std::nullopt) == Refusal{"global ceiling", milliseconds{1001}});
}

TEST_CASE("outbound_limiter: a 429 pause is only ever extended; a missing number means 30 s",
          "[channel_tg][unit][RULE-RATE-06]") {
    Clock clock;
    ctg::OutboundLimiter limiter(TelegramConfig{}, [&clock] { return clock.t; });

    REQUIRE(limiter.pause_for("Too Many Requests: retry after 10").applied == seconds{10});
    clock.t += seconds{2};
    REQUIRE(limiter.pause_for("Too Many Requests: retry after 3").applied == seconds{3});
    REQUIRE(limiter.allow(std::nullopt) == Refusal{"flood-wait cooldown", milliseconds{8000}});
    REQUIRE(limiter.pause_for("Too Many Requests").applied == seconds{30});
    REQUIRE(limiter.allow(std::nullopt) == Refusal{"flood-wait cooldown", milliseconds{30000}});
    REQUIRE(limiter.pause_for("Too Many Requests: retry after 60").applied == seconds{60});
    REQUIRE(limiter.allow(std::nullopt) == Refusal{"flood-wait cooldown", milliseconds{60000}});

    /* The wait reported is the time left, and the pause lifts once it has passed. */
    clock.t += seconds{20};
    REQUIRE(limiter.allow(std::nullopt) == Refusal{"flood-wait cooldown", milliseconds{40000}});
    clock.t += seconds{40};
    REQUIRE(limiter.allow(std::nullopt) == std::nullopt);

    /* Whatever number Telegram names, the pause is capped and the caller is told, so a log can say why: an absurd
       wait would otherwise block every answer for years. */
    const auto capped = limiter.pause_for("Too Many Requests: retry after 2147483647");
    REQUIRE(capped.applied == ctg::OutboundLimiter::kMaxFloodWait);
    REQUIRE(capped.capped);
}

TEST_CASE("outbound_limiter: the chat quota and the ceiling each burst and refill on the clock",
          "[channel_tg][unit][RULE-RATE-03][RULE-RATE-04]") {
    Clock clock;
    TelegramConfig config;
    config.outbound_rate = {3.0, 1.0};
    config.message_rate = {2.0, 1.0};
    ctg::OutboundLimiter limiter(config, [&clock] { return clock.t; });

    REQUIRE(limiter.allow(ChatId{1}) == std::nullopt);
    REQUIRE(limiter.allow(ChatId{1}) == std::nullopt); /* the chat's burst of 2 is spent; the ceiling has one left */
    REQUIRE(limiter.allow(ChatId{1}) == Refusal{"chat quota", milliseconds{1001}});
    REQUIRE(limiter.allow(ChatId{2}) == std::nullopt); /* a new chat starts full; that send spends the ceiling's last */
    REQUIRE(limiter.allow(ChatId{2}) == Refusal{"global ceiling", milliseconds{1001}});

    clock.t += seconds{1};
    REQUIRE(limiter.allow(ChatId{1}) == std::nullopt); /* one token back in each */
    REQUIRE(limiter.allow(ChatId{2}) == Refusal{"global ceiling", milliseconds{1001}});
}

TEST_CASE("outbound_limiter: the chat map holds 1,024 rows; the 1,025th forgets the first, which starts over full",
          "[channel_tg][unit][RULE-RATE-07]") {
    Clock clock;
    TelegramConfig config;
    config.outbound_rate = {1e9, 1e9}; /* the ceiling never refuses here */
    config.message_rate = {1.0, 0.0};  /* one send per chat, no refill */
    ctg::OutboundLimiter limiter(config, [&clock] { return clock.t; });

    static_assert(ctg::OutboundLimiter::kMaxChatBuckets == 1024);
    constexpr auto kLast = static_cast<ChatId>(ctg::OutboundLimiter::kMaxChatBuckets);
    for (ChatId chat = 1; chat <= kLast; ++chat) {
        REQUIRE(limiter.allow(chat) == std::nullopt);
    }
    REQUIRE(limiter.allow(ChatId{1}) == Refusal{"chat quota", milliseconds::max()});

    REQUIRE(limiter.allow(ChatId{kLast + 1}) == std::nullopt); /* the 1,025th chat forgets the smallest id */
    REQUIRE(limiter.allow(ChatId{2}) == Refusal{"chat quota", milliseconds::max()}); /* every other chat kept its own */
    REQUIRE(limiter.allow(ChatId{1}) == std::nullopt);                               /* forgotten, so full again */
    REQUIRE(limiter.allow(ChatId{1}) == Refusal{"chat quota", milliseconds::max()});
}

TEST_CASE("sender_limiter: the husband's tier is the configured id's alone, and nobody's while husband_user_id is 0",
          "[channel_tg][unit][RULE-RATE-01][RULE-ACCESS-02]") {
    Clock clock;
    TelegramConfig config;
    config.husband_user_id = 42;
    ctg::SenderLimiter limiter(config, [&clock] { return clock.t; });

    REQUIRE(limiter.tier_for(UserId{42}).burst == 20.0);
    REQUIRE(limiter.tier_for(UserId{42}).refill_per_sec == 2.0);
    REQUIRE(limiter.tier_for(UserId{7}).burst == 3.0);
    REQUIRE(limiter.tier_for(UserId{7}).refill_per_sec == 1.0 / 3.0);

    ctg::SenderLimiter unpinned(TelegramConfig{}, [&clock] { return clock.t; });
    REQUIRE(unpinned.tier_for(UserId{42}).burst == 3.0);
    REQUIRE(unpinned.tier_for(UserId{42}).refill_per_sec == 1.0 / 3.0);
}

TEST_CASE("sender_limiter: each sender bursts by tier, refills over time, and spends no other sender's tokens",
          "[channel_tg][unit][RULE-RATE-01]") {
    Clock clock;
    TelegramConfig config;
    config.husband_user_id = 42;
    config.husband_rate = {3.0, 2.0};
    config.contact_rate = {1.0, 1.0};
    ctg::SenderLimiter limiter(config, [&clock] { return clock.t; });

    REQUIRE(limiter.allow(UserId{7}) == std::nullopt);
    REQUIRE(limiter.allow(UserId{7}) == milliseconds{1001});
    REQUIRE(limiter.allow(UserId{7}) == milliseconds{1001}); /* a refused draw costs nothing more */
    REQUIRE(limiter.allow(UserId{42}) == std::nullopt);
    REQUIRE(limiter.allow(UserId{42}) == std::nullopt);
    REQUIRE(limiter.allow(UserId{42}) == std::nullopt);
    REQUIRE(limiter.allow(UserId{42}) == milliseconds{501});
    REQUIRE(limiter.allow(UserId{8}) == std::nullopt); /* another contact starts full */

    clock.t += seconds{1};
    REQUIRE(limiter.allow(UserId{7}) == std::nullopt);  /* the contact got one token back */
    REQUIRE(limiter.allow(UserId{42}) == std::nullopt); /* the husband two */
    REQUIRE(limiter.allow(UserId{42}) == std::nullopt);
    REQUIRE(limiter.allow(UserId{42}) == milliseconds{501});
    REQUIRE(limiter.allow(UserId{7}) == milliseconds{1001});
}
