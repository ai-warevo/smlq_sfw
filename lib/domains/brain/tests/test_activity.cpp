/** @file test_activity.cpp the derived activity state: the shared night's two edges across midnight, the chatting
    window, the idle default, the answer being the injected clock's, and the proactive policy reading the same engine */

#include "brain/activity.hpp"
#include "brain/proactive.hpp"

#include "testing.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

namespace core = aw::smlq_sfw::core;
namespace brain = aw::smlq_sfw::brain;
namespace plat = aw::smlq_sfw::platform;
namespace btesting = aw::smlq_sfw::brain::testing;

namespace {

/* The chat whose state a case asks about; the state is per chat only through the conversation, which is why any id
   would do. */
constexpr core::ChatId kChat = 424242;

/* Midnight to 08:00 is the night the defaults describe, so 22:00 is the first night minute and 08:00 the first day one. */
constexpr std::uint16_t kNight = 22U * 60U;
constexpr std::uint16_t kMorning = 8U * 60U;

/* What the engine answered for one chat at one instant, with his last message where a case has one: the store's
   timestamp is a `core::Timestamp`, so that is the one conversion this helper makes. */
core::ActivityState answer_at(const std::shared_ptr<brain::IActivityEngine>& engine,
                              std::chrono::system_clock::time_point now,
                              std::optional<std::chrono::system_clock::time_point> last_inbound_at = std::nullopt) {
    if (!last_inbound_at) return engine->state(kChat, now, std::nullopt);
    return engine->state(kChat, now, std::chrono::time_point_cast<core::Timestamp::duration>(*last_inbound_at));
}

/* What the policy answers at one instant, with the calendar the engine itself would read: the same UTC zone, so the
   two cannot disagree about a moment. */
std::optional<core::ProactiveSuppression> refusal_at(brain::ProactivePolicy& policy,
                                                     std::chrono::system_clock::time_point now) {
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(now.time_since_epoch()).count();
    const auto local = btesting::utc_calendar(seconds);
    REQUIRE(local.has_value());
    if (!local) return std::nullopt; /* the REQUIRE above already failed the case */
    return policy.refuse(kChat, now, *local);
}

/* Initiative on, every other bound at its documented default. */
core::ProactiveConfig enabled_config() {
    core::ProactiveConfig cfg;
    cfg.enabled = true;
    return cfg;
}

} // namespace

/* The window is half-open and it wraps midnight: 22:00 is night and 08:00 is morning, and the three hours before
   midnight and the eight after it are one night rather than two. `QuietHours` is asserted on its own minutes as well,
   so a wrong hour-to-minute conversion cannot hide behind a calendar that agrees with it. */
TEST_CASE("brain: the night is half-open and wraps midnight", "[brain][presence]") {
    const auto quiet = brain::QuietHours{core::QuietHoursConfig{}};
    SECTION("the minutes either side of both edges") {
        REQUIRE_FALSE(quiet.contains(kNight - 1)); /* 21:59 */
        REQUIRE(quiet.contains(kNight));           /* 22:00 */
        REQUIRE(quiet.contains(0));                /* midnight */
        REQUIRE(quiet.contains(kMorning - 1));     /* 07:59 */
        REQUIRE_FALSE(quiet.contains(kMorning));   /* 08:00 */
    }
    SECTION("the engine reads the same edges on the injected clock") {
        auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
        const auto engine = btesting::make_activity_engine(telemetry);
        REQUIRE(answer_at(engine, btesting::utc_at(15, 21, 59)) == core::ActivityState::idle);
        REQUIRE(answer_at(engine, btesting::utc_at(15, 22, 0)) == core::ActivityState::sleeping);
        REQUIRE(answer_at(engine, btesting::utc_at(15, 23, 59)) == core::ActivityState::sleeping);
        REQUIRE(answer_at(engine, btesting::utc_at(16, 0, 0)) == core::ActivityState::sleeping);
        REQUIRE(answer_at(engine, btesting::utc_at(16, 7, 59)) == core::ActivityState::sleeping);
        REQUIRE(answer_at(engine, btesting::utc_at(16, 8, 0)) == core::ActivityState::idle);
    }
}

/* The window is `presence.chatting_window_min` — ten by default — and it is half-open like the night: a message that
   old is not a conversation any more. No last message at all is the idle default, and a message dated after `now` (a
   clock that moved between the store's write and this read) is recent. */
TEST_CASE("brain: a chat is chatting while his last message is inside the window", "[brain][presence]") {
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    const auto engine = btesting::make_activity_engine(telemetry);
    const auto noon = btesting::utc_at(15, 12, 0);
    SECTION("the default window is ten minutes, half-open") {
        REQUIRE(answer_at(engine, noon, noon - std::chrono::minutes{9}) == core::ActivityState::chatting);
        REQUIRE(answer_at(engine, noon, noon - std::chrono::minutes{10}) == core::ActivityState::idle);
        REQUIRE(answer_at(engine, noon, noon - std::chrono::hours{1}) == core::ActivityState::idle);
    }
    SECTION("no last message is idle") {
        REQUIRE(answer_at(engine, noon) == core::ActivityState::idle);
    }
    SECTION("a message dated after the clock is recent") {
        REQUIRE(answer_at(engine, noon, noon + std::chrono::minutes{1}) == core::ActivityState::chatting);
    }
    SECTION("the window is the configured one, not a constant") {
        const auto narrow = btesting::make_activity_engine(telemetry, {}, core::PresenceConfig{5});
        REQUIRE(answer_at(narrow, noon, noon - std::chrono::minutes{4}) == core::ActivityState::chatting);
        REQUIRE(answer_at(narrow, noon, noon - std::chrono::minutes{5}) == core::ActivityState::idle);
        /* 0 is legal and means the chat is never in a conversation. */
        const auto off = btesting::make_activity_engine(telemetry, {}, core::PresenceConfig{0});
        REQUIRE(answer_at(off, noon, noon) == core::ActivityState::idle);
    }
}

/* `sleeping` wins over `chatting`: his message at 03:00 does not make her available, it waits for the morning. */
TEST_CASE("brain: the night wins over a conversation", "[brain][presence]") {
    const auto engine = btesting::make_activity_engine(std::make_shared<core::ITelemetry>());
    const auto night = btesting::utc_at(15, 23, 30);
    REQUIRE(answer_at(engine, night, night - std::chrono::minutes{1}) == core::ActivityState::sleeping);
}

/* Without the host's zone neither the night nor the day can be told, and writing at 03:00 is the worse mistake of the
   two: the chat reads as sleeping, the side the proactive tick takes when its own calendar read fails. */
TEST_CASE("brain: an unreadable local calendar is the night", "[brain][presence]") {
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    const std::shared_ptr<brain::IActivityEngine> engine =
        brain::create_activity_engine(core::QuietHoursConfig{}, core::PresenceConfig{}, telemetry,
                                      [](std::int64_t) -> std::optional<plat::LocalCalendar> { return std::nullopt; });
    REQUIRE(answer_at(engine, btesting::utc_at(15, 12, 0)) == core::ActivityState::sleeping);
    REQUIRE(telemetry->activity_states.at(static_cast<std::size_t>(core::ActivityState::sleeping)).load() == 1);
}

/* The answer is the clock the caller passes and nothing else: the same instant answers the same state however often it
   is asked, the window's edge is where the answer changes, and every answer is one `Debug` line naming the state and
   the chat and one `activity_state_total{state}` series. */
TEST_CASE("brain: the state is the injected clock's, and every answer is recorded", "[brain][presence]") {
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    const auto engine = btesting::make_activity_engine(telemetry);
    const auto first = btesting::utc_at(15, 12, 0);
    const auto newest = std::optional<std::chrono::system_clock::time_point>{first - std::chrono::minutes{2}};

    btesting::LogCapture log;
    REQUIRE(answer_at(engine, first, newest) == core::ActivityState::chatting);
    /* The same call again: the clock is the argument's, so nothing has moved and nothing was cached. */
    REQUIRE(answer_at(engine, first, newest) == core::ActivityState::chatting);
    /* Ten minutes on, the same message is outside the window. */
    REQUIRE(answer_at(engine, first + std::chrono::minutes{10}, newest) == core::ActivityState::idle);

    REQUIRE(telemetry->activity_states.at(static_cast<std::size_t>(core::ActivityState::chatting)).load() == 2);
    REQUIRE(telemetry->activity_states.at(static_cast<std::size_t>(core::ActivityState::idle)).load() == 1);
    const auto line = log.line_containing(spdlog::level::debug, "activity: state=chatting");
    REQUIRE(line.contains("chat_id=424242"));
}

/* The proactive policy's night is the engine's window, not a second copy: with the shared night moved to 23:00–05:00 the
   policy follows it, and its cooldown, budget and override keep answering as before. */
TEST_CASE("brain: the proactive policy reads the same window", "[brain][presence]") {
    const auto late_night = core::QuietHoursConfig{.start_minute = 23U * 60U, .end_minute = 5U * 60U};
    brain::ProactivePolicy policy{enabled_config(),
                                  btesting::make_activity_engine(std::make_shared<core::ITelemetry>(), late_night)};
    SECTION("the policy's night is the engine's") {
        REQUIRE_FALSE(refusal_at(policy, btesting::utc_at(15, 22, 30)));
        REQUIRE(refusal_at(policy, btesting::utc_at(15, 23, 0)) == core::ProactiveSuppression::quiet_hours);
        REQUIRE(refusal_at(policy, btesting::utc_at(16, 4, 59)) == core::ProactiveSuppression::quiet_hours);
        REQUIRE_FALSE(refusal_at(policy, btesting::utc_at(16, 5, 0)));
    }
}
