/** @file test_proactive.cpp the proactive policy's four bounds, the tick's one intent and the tick coroutine's shape */

#include "brain/proactive.hpp"
#include "character/proactive_engine.hpp"
#include "core/events/proactive.hpp"
#include "core/trace_id.hpp"

#include "testing.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/operation_canceled_exception.hpp>
#include <aw/tpl/threading/cancellation_token_source.hpp>
#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace core = aw::smlq_sfw::core;
namespace brain = aw::smlq_sfw::brain;
namespace plat = aw::smlq_sfw::platform;
namespace events = aw::smlq_sfw::core::events;
namespace tasks = aw::tpl::threading::tasks;
namespace btesting = aw::smlq_sfw::brain::testing;

namespace {

/* The chat she writes first to; any nonzero id would do. */
constexpr core::ChatId kOwnerChat = 424242;

/* The test's zone is UTC, so every instant is one a reader can check by hand: 2026-01-<day> at the local time the case
   names. A month that is always 31 days long keeps the offsets between two cases in a day's arithmetic. */
std::chrono::system_clock::time_point at(int day, int hour, int minute) {
    const auto instant = std::chrono::sys_days{std::chrono::year{2026} / 1 / day} + std::chrono::hours{hour} +
                         std::chrono::minutes{minute};
    return std::chrono::system_clock::time_point{
        std::chrono::duration_cast<std::chrono::seconds>(instant.time_since_epoch())};
}

/* The calendar the engine is handed for that instant: the same fields, read back the way platform::local_calendar
   reads a host's zone. */
std::optional<plat::LocalCalendar> utc_calendar(std::int64_t unix_seconds) {
    const auto instant = std::chrono::sys_seconds{std::chrono::seconds{unix_seconds}};
    const auto day = std::chrono::floor<std::chrono::days>(instant);
    const std::chrono::year_month_day date{day};
    const std::chrono::hh_mm_ss parts{instant - day};
    return plat::LocalCalendar{static_cast<int>(date.year()),
                               static_cast<int>(static_cast<unsigned>(date.month())),
                               static_cast<int>(static_cast<unsigned>(date.day())),
                               static_cast<int>(parts.hours().count()),
                               static_cast<int>(parts.minutes().count()),
                               static_cast<int>(parts.seconds().count())};
}

std::int64_t seconds_of(std::chrono::system_clock::time_point value) {
    return std::chrono::duration_cast<std::chrono::seconds>(value.time_since_epoch()).count();
}

/* The policy's answer for one moment, with the calendar the engine would hand it. */
std::optional<core::ProactiveSuppression> refusal(brain::ProactivePolicy& policy,
                                                  std::chrono::system_clock::time_point now) {
    const auto local = utc_calendar(seconds_of(now));
    REQUIRE(local.has_value());
    if (!local) return std::nullopt; /* the REQUIRE above already failed the case */
    return policy.refuse(kOwnerChat, now, *local);
}

/* Initiative on, every other bound at its documented default: six hours, two a day, the shared night respected. */
core::ProactiveConfig enabled_config() {
    core::ProactiveConfig cfg;
    cfg.enabled = true;
    return cfg;
}

/* What reached the bus: the intent's fields are only readable while the delivery holds the lock. */
struct Capture {
    std::mutex mu;
    std::vector<events::ProactiveIntentEvent> intents;
};

/* One sleeper that records the delay and cancels the loop on its second call: the first wait passes at once, so the
   case runs without waiting a minute and still asserts what the loop asked for. */
struct SleepThenCancel {
    std::shared_ptr<std::vector<std::chrono::milliseconds>> asked =
        std::make_shared<std::vector<std::chrono::milliseconds>>();
    std::shared_ptr<std::mutex> mu = std::make_shared<std::mutex>();

    tasks::detail::CancelableSleepAwaiter operator()(std::chrono::milliseconds delay,
                                                     aw::tpl::threading::CancellationToken token) const {
        const bool first = [&] {
            std::scoped_lock lock(*mu);
            asked->push_back(delay);
            return asked->size() == 1;
        }();
        if (!first) throw aw::tpl::OperationCanceledException{};
        return {std::chrono::milliseconds{0}, token};
    }
};

} // namespace

/* The cooldown is a duration from the last intent, and its boundary is half-open: the sixth hour is a new moment, one
   second earlier is not. */
TEST_CASE("brain: one proactive write per cooldown, measured from the intent's own moment", "[brain][proactive]") {
    brain::ProactivePolicy policy{enabled_config(), core::QuietHoursConfig{}};
    REQUIRE_FALSE(refusal(policy, at(15, 12, 0))); /* allowed, and recorded */
    REQUIRE(refusal(policy, at(15, 12, 1)) == core::ProactiveSuppression::cooldown);
    REQUIRE(refusal(policy, at(15, 17, 59)) == core::ProactiveSuppression::cooldown);
    REQUIRE_FALSE(refusal(policy, at(15, 18, 0))); /* exactly six hours later */
}

/* Two a chat a day, counted on the local calendar the operator lives by: a day's budget is spent before midnight and
   whole again after it. */
TEST_CASE("brain: the daily budget is two per local calendar day and resets after midnight", "[brain][proactive]") {
    brain::ProactivePolicy policy{enabled_config(), core::QuietHoursConfig{}};
    REQUIRE_FALSE(refusal(policy, at(15, 8, 0)));
    REQUIRE_FALSE(refusal(policy, at(15, 14, 0)));
    /* Six hours after the second, so the cooldown has passed and the day's two are what stop it. */
    REQUIRE(refusal(policy, at(15, 20, 0)) == core::ProactiveSuppression::daily_budget);
    /* Midnight has passed and so have twelve hours: the new day starts with its two. */
    REQUIRE_FALSE(refusal(policy, at(16, 8, 0)));
    REQUIRE_FALSE(refusal(policy, at(16, 14, 0)));
    REQUIRE(refusal(policy, at(16, 20, 0)) == core::ProactiveSuppression::daily_budget);
}

/* Night is half-open 22:00–08:00: 22:00 belongs to it and 08:00 does not, and a fresh policy keeps the cooldown out of
   each section's way. */
TEST_CASE("brain: quiet hours are the half-open window 22:00 to 08:00", "[brain][proactive]") {
    const auto answer_at = [](int hour, int minute) {
        brain::ProactivePolicy policy{enabled_config(), core::QuietHoursConfig{}};
        return refusal(policy, at(15, hour, minute));
    };
    SECTION("21:59 is still day") {
        REQUIRE_FALSE(answer_at(21, 59));
    }
    SECTION("22:00 is night") {
        REQUIRE(answer_at(22, 0) == core::ProactiveSuppression::quiet_hours);
    }
    SECTION("03:00 is night") {
        REQUIRE(answer_at(3, 0) == core::ProactiveSuppression::quiet_hours);
    }
    SECTION("07:59 is night") {
        REQUIRE(answer_at(7, 59) == core::ProactiveSuppression::quiet_hours);
    }
    SECTION("08:00 is day") {
        REQUIRE_FALSE(answer_at(8, 0));
    }
}

/* The owner's override is explicit and total: with it set the night is an ordinary time, and nothing else — not a
   cooldown, not a budget — bypasses the window. */
TEST_CASE("brain: proactive.ignore_quiet_hours is the owner's one override", "[brain][proactive]") {
    brain::ProactivePolicy quiet{enabled_config(), core::QuietHoursConfig{}};
    REQUIRE(refusal(quiet, at(15, 23, 0)) == core::ProactiveSuppression::quiet_hours);

    auto overridden = enabled_config();
    overridden.ignore_quiet_hours = true;
    brain::ProactivePolicy awake{overridden, core::QuietHoursConfig{}};
    REQUIRE_FALSE(refusal(awake, at(15, 23, 0)));
}

/* Off by default: a companion that writes first before being asked to is spam, so the switch alone decides and comes
   before every other bound — the override of night included. */
TEST_CASE("brain: initiative is off until proactive.enabled is set", "[brain][proactive]") {
    brain::ProactivePolicy off{core::ProactiveConfig{}, core::QuietHoursConfig{}};
    REQUIRE(refusal(off, at(15, 12, 0)) == core::ProactiveSuppression::disabled);

    auto override_only = core::ProactiveConfig{};
    override_only.ignore_quiet_hours = true;
    brain::ProactivePolicy still_off{override_only, core::QuietHoursConfig{}};
    REQUIRE(refusal(still_off, at(15, 23, 0)) == core::ProactiveSuppression::disabled);
}

/* One intent per allowed tick, its trace and sequence its own, and a refused tick counted by its reason with nothing
   published — the two halves of "recorded, never retried". */
TEST_CASE("brain: an allowed tick publishes one intent and a refused one is only counted", "[brain][proactive]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto captured = std::make_shared<Capture>();
    const auto subscription = bus->subscribe<events::ProactiveIntentEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [captured](events::ProactiveIntentEvent intent) -> tasks::Task<void> {
            std::scoped_lock lock(captured->mu);
            captured->intents.push_back(std::move(intent));
            co_return;
        });
    btesting::LogCapture log;
    const auto clock = at(15, 12, 0);
    brain::ProactiveEngine engine{bus,
                                  telemetry,
                                  std::make_shared<brain::ProactivePolicy>(enabled_config(), core::QuietHoursConfig{}),
                                  kOwnerChat,
                                  [clock] { return clock; },
                                  btesting::RecordingSleep{},
                                  core::make_trace_id_fn(std::make_shared<core::SequentialTraceIdSource>()),
                                  &utc_calendar};

    REQUIRE(engine.tick(at(15, 12, 0)));
    /* One minute later the cooldown is still on, and nothing is published for that occurrence. */
    REQUIRE_FALSE(engine.tick(at(15, 12, 1)));
    REQUIRE(engine.tick(at(15, 18, 0)));

    const auto delivered = [&captured] {
        std::scoped_lock lock(captured->mu);
        return captured->intents.size();
    };
    REQUIRE(btesting::wait_until([&delivered] { return delivered() == 2; }));
    {
        std::scoped_lock lock(captured->mu);
        /* The bus promises no delivery order, so the two intents are read by their own sequence: an intent has no
           message id, and the engine's counter is what places it in the chat. */
        auto intents = captured->intents;
        REQUIRE(intents.size() == 2);
        std::ranges::sort(intents, {}, &events::ProactiveIntentEvent::sequence);
        const auto& first = intents.at(0);
        REQUIRE(first.chat_id == kOwnerChat);
        REQUIRE(first.sequence == 1);
        REQUIRE(first.reason == events::ProactiveTrigger::timer);
        REQUIRE(first.due_at == std::chrono::time_point_cast<core::Timestamp::duration>(at(15, 12, 0)));
        REQUIRE(first.trace_id == core::SequentialTraceIdSource::for_index(1));
        REQUIRE(intents.at(1).sequence == 2);
        REQUIRE(intents.at(1).trace_id == core::SequentialTraceIdSource::for_index(3));
    }
    REQUIRE(telemetry->proactive_attempts.load() == 3);
    REQUIRE(telemetry->proactive_refusals.at(static_cast<std::size_t>(core::ProactiveSuppression::cooldown)).load() ==
            1);
    /* The reason is in the log, the generated text never is — there is none on this path. */
    REQUIRE(!log.line_containing(spdlog::level::debug, "reason=cooldown").empty());
    REQUIRE(!log.line_containing(spdlog::level::info, "trigger=timer").empty());
}

/* A host whose zone cannot be resolved may not be written to: the night is the safe side of a calendar it cannot read,
   and the reason is the one the metric carries. */
TEST_CASE("brain: a tick that cannot read the local calendar writes nothing", "[brain][proactive]") {
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    const auto no_zone = [](std::int64_t) -> std::optional<plat::LocalCalendar> { return std::nullopt; };
    brain::ProactiveEngine engine{std::make_shared<aw::tobus::InProcessBus>(),
                                  telemetry,
                                  std::make_shared<brain::ProactivePolicy>(enabled_config(), core::QuietHoursConfig{}),
                                  kOwnerChat,
                                  [] { return at(15, 12, 0); },
                                  btesting::RecordingSleep{},
                                  core::make_trace_id_fn(std::make_shared<core::SequentialTraceIdSource>()),
                                  no_zone};
    REQUIRE_FALSE(engine.tick(at(15, 12, 0)));
    REQUIRE(telemetry->proactive_attempts.load() == 1);
    REQUIRE(
        telemetry->proactive_refusals.at(static_cast<std::size_t>(core::ProactiveSuppression::quiet_hours)).load() ==
        1);
}

/* The loop's own shape: one minute between asks, the first ask one minute in, and a cancellation that ends it without a
   final tick. */
TEST_CASE("brain: the tick coroutine asks once a minute and ends on cancel", "[brain][proactive]") {
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto sleep = SleepThenCancel{};
    brain::ProactiveEngine engine{std::make_shared<aw::tobus::InProcessBus>(),
                                  telemetry,
                                  std::make_shared<brain::ProactivePolicy>(enabled_config(), core::QuietHoursConfig{}),
                                  kOwnerChat,
                                  [] { return at(15, 12, 0); },
                                  sleep,
                                  core::make_trace_id_fn(std::make_shared<core::SequentialTraceIdSource>()),
                                  &utc_calendar};
    aw::tpl::threading::CancellationTokenSource cancel;
    tasks::TaskGroup group;
    std::exception_ptr error;
    tasks::co_spawn(group, engine.run(cancel.token()), [&error](std::exception_ptr ep) { error = ep; });
    group.wait();
    REQUIRE(!error);

    REQUIRE(sleep.asked->size() == 2); /* the second call is what ended the loop */
    REQUIRE(sleep.asked->at(0) == std::chrono::seconds{brain::kProactiveTick});
    REQUIRE(brain::kProactiveTick == std::chrono::seconds{60});
    /* The one tick the first wait allowed asked the policy; nothing is sent to a cancelled run. */
    REQUIRE(telemetry->proactive_attempts.load() == 1);
}
