/** @file test_mood.cpp the mood engine over the store: the neutral baseline, the return toward it, the clamped signal,
    the determinism of one update, the persisted row and the one Warn a row this build cannot use produces */

#include "brain/mood.hpp"

#include "testing.hpp"

#include "core/trace_id.hpp"

#include <catch2/catch_test_macros.hpp>
#include <spdlog/spdlog.h>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace brain = aw::smlq_sfw::brain;
namespace btesting = aw::smlq_sfw::brain::testing;
namespace core = aw::smlq_sfw::core;
namespace tasks = aw::tpl::threading::tasks;

namespace {

core::TraceId trace() {
    return core::SequentialTraceIdSource::for_index(1);
}

core::Timestamp at(std::int64_t unix_seconds) {
    return core::Timestamp{std::chrono::seconds{unix_seconds}};
}

/* A wall clock the test sets: the elapsed-time step is measured on it, so the test owns time. */
struct WallClock {
    core::Timestamp t = at(1765000000);
    [[nodiscard]] core::Timestamp operator()() const { return t; }
    void advance(std::chrono::milliseconds delta) { t += delta; }
};

/* The store's mood surface, scripted: `row` is what a read answers, the two failures are the store's error paths and
   `writes`/`last` are what the engine wrote. A write that succeeds keeps the row, as the real store does, so the next
   read in a case sees it. */
struct MoodStore final : btesting::NullMemoryStore {
    std::optional<core::MoodRecord> row;
    std::optional<core::ErrorCode> read_fail;
    std::optional<core::ErrorCode> write_fail;
    int writes = 0;
    core::MoodRecord last{};

    [[nodiscard]] tasks::Task<std::expected<std::optional<core::MoodRecord>, core::Error>>
    mood_state(core::TraceId trace_id, core::ChatId) override {
        if (read_fail) {
            co_return std::unexpected(core::Error{*read_fail, "scripted mood read failure", trace_id});
        }
        co_return row;
    }

    [[nodiscard]] tasks::Task<std::expected<void, core::Error>> save_mood_state(core::TraceId trace_id,
                                                                                core::MoodRecord record) override {
        if (write_fail) {
            co_return std::unexpected(core::Error{*write_fail, "scripted mood write failure", trace_id});
        }
        ++writes;
        last = record;
        row = record;
        co_return std::expected<void, core::Error>{};
    }
};

constexpr core::ChatId kChat = 7;

core::MoodRecord mood(core::ChatId chat_id, double valence, double arousal, double energy, std::int64_t updated_at) {
    return core::MoodRecord{
        .chat_id = chat_id, .valence = valence, .arousal = arousal, .energy = energy, .updated_at = at(updated_at)};
}

} // namespace

TEST_CASE("brain: a chat with no stored state answers the neutral baseline", "[brain][mood]") {
    auto store = std::make_shared<MoodStore>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    btesting::LogCapture logs;
    auto clock = std::make_shared<WallClock>();
    auto engine = brain::create_mood_engine(store, telemetry, [c = clock] { return (*c)(); });

    const auto state = engine->state(trace(), kChat).result();
    REQUIRE(state.valence == 0.0);
    REQUIRE(state.arousal == 0.5);
    REQUIRE(state.energy == 0.5);
    REQUIRE(state.label() == core::MoodLabel::neutral);
    /* The ordinary first message: no row, no Warn, no write, one load. */
    REQUIRE(store->writes == 0);
    REQUIRE(telemetry->mood_loads.load() == 1);
    REQUIRE(logs.line_containing(spdlog::level::warn, "mood").empty());
}

TEST_CASE("brain: the label splits the valence at its two thresholds", "[brain][mood]") {
    REQUIRE(brain::MoodState{.valence = 0.2}.label() == core::MoodLabel::happy);
    REQUIRE(brain::MoodState{.valence = 0.19}.label() == core::MoodLabel::neutral);
    REQUIRE(brain::MoodState{}.label() == core::MoodLabel::neutral);
    REQUIRE(brain::MoodState{.valence = -0.19}.label() == core::MoodLabel::neutral);
    REQUIRE(brain::MoodState{.valence = -0.2}.label() == core::MoodLabel::sad);
}

/* The step is a fraction of the gap, so the numbers below are exact in binary: half an hour is half the gap and an
   hour is the baseline. */
TEST_CASE("brain: an update returns toward the baseline for the elapsed time", "[brain][mood]") {
    auto store = std::make_shared<MoodStore>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto clock = std::make_shared<WallClock>();
    auto engine = brain::create_mood_engine(store, telemetry, [c = clock] { return (*c)(); });
    store->row = mood(kChat, -0.5, 0.25, 0.75, 1765000000);

    /* The step alone, as the engine applies it: each component closes its share of the gap. */
    const auto step = brain::return_toward_baseline(brain::MoodState{.valence = -0.5, .arousal = 0.25, .energy = 0.75},
                                                    std::chrono::minutes{30});
    REQUIRE(step.valence == 0.25);
    REQUIRE(step.arousal == 0.125);
    REQUIRE(step.energy == -0.125);
    REQUIRE(brain::return_toward_baseline(brain::MoodState{.valence = -0.5}, std::chrono::milliseconds{-1}).valence ==
            0.0);

    /* Half an hour on the clock: the same half-gap, and the engine writes the instant it used — floored to the whole
       second the store keeps. */
    clock->advance(std::chrono::minutes{30} + std::chrono::milliseconds{500});
    const auto half = engine->update(trace(), kChat, brain::MoodSignal{}).result();
    REQUIRE(half.has_value());
    REQUIRE(half->valence == -0.25);
    REQUIRE(half->arousal == 0.375);
    REQUIRE(half->energy == 0.625);
    REQUIRE(store->writes == 1);
    REQUIRE(store->last.updated_at == at(1765000000) + std::chrono::minutes{30});

    /* An hour is the baseline, and more quiet is still the baseline. */
    for (const auto quiet : {std::chrono::hours{1}, std::chrono::hours{3}}) {
        store->row = mood(kChat, -0.5, 0.25, 0.75, 1765000000);
        clock->t = at(1765000000);
        clock->advance(quiet);
        const auto back = engine->update(trace(), kChat, brain::MoodSignal{}).result();
        REQUIRE(back.has_value());
        REQUIRE(back->valence == 0.0);
        REQUIRE(back->arousal == 0.5);
        REQUIRE(back->energy == 0.5);
    }

    /* A clock that moved back is no step at all, never a negative one. */
    store->row = mood(kChat, -0.5, 0.25, 0.75, 1765000000);
    clock->t = at(1765000000) - std::chrono::minutes{5};
    const auto held = engine->update(trace(), kChat, brain::MoodSignal{}).result();
    REQUIRE(held.has_value());
    REQUIRE(held->valence == -0.5);
    REQUIRE(held->arousal == 0.25);
    REQUIRE(held->energy == 0.75);
}

TEST_CASE("brain: an update applies the signal and clamps every bound", "[brain][mood]") {
    auto store = std::make_shared<MoodStore>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    btesting::LogCapture logs;
    auto clock = std::make_shared<WallClock>();
    auto engine = brain::create_mood_engine(store, telemetry, [c = clock] { return (*c)(); });

    /* A signal may ask to leave the bounds and simply cannot: every component stops at its own. */
    const auto up =
        engine->update(trace(), kChat, brain::MoodSignal{.valence = 5.0, .arousal = -2.0, .energy = 7.0}).result();
    REQUIRE(up.has_value());
    REQUIRE(up->valence == 1.0);
    REQUIRE(up->arousal == 0.0);
    REQUIRE(up->energy == 1.0);
    REQUIRE(up->label() == core::MoodLabel::happy);
    /* The log carries the label and the components, never any message text: the engine is handed none. */
    REQUIRE_FALSE(logs.line_containing(spdlog::level::debug, "label=happy").empty());
    REQUIRE_FALSE(logs.line_containing(spdlog::level::debug, "valence=1.000").empty());

    /* The other direction, from the row the first update wrote: no elapsed time has passed on the same clock. */
    const auto down =
        engine->update(trace(), kChat, brain::MoodSignal{.valence = -5.0, .arousal = 2.0, .energy = -7.0}).result();
    REQUIRE(down.has_value());
    REQUIRE(down->valence == -1.0);
    REQUIRE(down->arousal == 1.0);
    REQUIRE(down->energy == 0.0);
    REQUIRE(down->label() == core::MoodLabel::sad);
    REQUIRE(store->writes == 2);
}

/* One accepted message is one update and one write, and the same signal at the same instant leaves the same state:
   the engine holds nothing between calls. */
TEST_CASE("brain: one update writes one row and the same signal leaves the same state", "[brain][mood]") {
    auto first_store = std::make_shared<MoodStore>();
    auto second_store = std::make_shared<MoodStore>();
    first_store->row = mood(kChat, -0.5, 0.25, 0.75, 1765000000);
    second_store->row = mood(kChat, -0.5, 0.25, 0.75, 1765000000);
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto first_clock = std::make_shared<WallClock>();
    auto second_clock = std::make_shared<WallClock>();
    first_clock->advance(std::chrono::minutes{15});
    second_clock->advance(std::chrono::minutes{15});
    auto first = brain::create_mood_engine(first_store, telemetry, [c = first_clock] { return (*c)(); });
    auto second = brain::create_mood_engine(second_store, telemetry, [c = second_clock] { return (*c)(); });

    const brain::MoodSignal signal{.valence = 0.3, .arousal = -0.125};
    const auto one = first->update(trace(), kChat, signal).result();
    const auto two = second->update(trace(), kChat, signal).result();
    REQUIRE(one.has_value());
    REQUIRE(two.has_value());
    REQUIRE(one->valence == two->valence);
    REQUIRE(one->arousal == two->arousal);
    REQUIRE(one->energy == two->energy);
    REQUIRE(first_store->writes == 1);
    REQUIRE(second_store->writes == 1);
    REQUIRE(first_store->last.updated_at == second_store->last.updated_at);

    /* The same computation twice: a quarter of the gap gone, then the signal on top. */
    REQUIRE(one->valence == -0.5 + 0.125 + 0.3);
    REQUIRE(one->arousal == 0.25 + 0.0625 - 0.125);
    REQUIRE(one->energy == 0.75 - 0.0625);
}

TEST_CASE("brain: the state survives an engine reload", "[brain][mood]") {
    auto store = std::make_shared<MoodStore>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto clock = std::make_shared<WallClock>();
    auto writing = brain::create_mood_engine(store, telemetry, [c = clock] { return (*c)(); });
    const auto written = writing->update(trace(), kChat, brain::MoodSignal{.valence = 0.4, .arousal = 0.25}).result();
    REQUIRE(written.has_value());

    /* A second engine over the same store, as the next run reads what the previous one left. */
    auto reading = brain::create_mood_engine(store, telemetry, [c = clock] { return (*c)(); });
    const auto loaded = reading->state(trace(), kChat).result();
    REQUIRE(loaded.valence == written->valence);
    REQUIRE(loaded.arousal == written->arousal);
    REQUIRE(loaded.energy == written->energy);
    REQUIRE(loaded.label() == written->label());
}

TEST_CASE("brain: a row this build cannot use is one Warn and the baseline", "[brain][mood]") {
    auto store = std::make_shared<MoodStore>();
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto clock = std::make_shared<WallClock>();
    auto engine = brain::create_mood_engine(store, telemetry, [c = clock] { return (*c)(); });
    btesting::LogCapture logs;

    SECTION("an out-of-range component") {
        store->row = mood(kChat, 5.0, 0.5, 0.5, 1765000000);
    }
    SECTION("a non-finite component") {
        store->row = mood(kChat, std::nan(""), 0.5, 0.5, 1765000000);
    }
    SECTION("a read that failed") {
        store->read_fail = core::ErrorCode::storage_query_fail;
    }

    const auto state = engine->state(trace(), kChat).result();
    REQUIRE(state.valence == 0.0);
    REQUIRE(state.arousal == 0.5);
    REQUIRE(state.energy == 0.5);
    REQUIRE_FALSE(logs.line_containing(spdlog::level::warn, "mood_state_invalid").empty());
    REQUIRE(telemetry->mood_loads.load() == 1);
    /* The fallback state is still the state the reply saw, so the gauges carry the baseline. */
    REQUIRE(telemetry->mood_band.load() == static_cast<int>(core::MoodLabel::neutral));
    /* The baseline is not a write: a read never moves the row. */
    REQUIRE(store->writes == 0);
}

/* The write is the one failure the engine can return: it reported the error, moved no counter and left the row. */
TEST_CASE("brain: a failed write is the error and moves no counter", "[brain][mood]") {
    auto store = std::make_shared<MoodStore>();
    store->write_fail = core::ErrorCode::storage_query_fail;
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    auto clock = std::make_shared<WallClock>();
    auto engine = brain::create_mood_engine(store, telemetry, [c = clock] { return (*c)(); });

    const auto updated = engine->update(trace(), kChat, brain::MoodSignal{.valence = 0.4}).result();
    REQUIRE_FALSE(updated.has_value());
    REQUIRE(updated.error().code == core::ErrorCode::storage_query_fail);
    REQUIRE(store->writes == 0);
    REQUIRE(telemetry->mood_loads.load() == 1);
    for (const auto label : {core::MoodLabel::sad, core::MoodLabel::neutral, core::MoodLabel::happy}) {
        REQUIRE(telemetry->mood_updates.at(static_cast<std::size_t>(label)).load() == 0);
    }
    /* Nothing moved, so the state gauges were not told a new state. */
    REQUIRE(telemetry->mood_sets.load() == 0);
}

/* The counters: an applied update by the label it left, and every read of a chat's state, the update's own included. */
TEST_CASE("brain: the mood counters follow the label and the loads", "[brain][mood]") {
    auto store = std::make_shared<MoodStore>();
    store->row = mood(kChat, 0.5, 0.5, 0.5, 1765000000);
    auto telemetry = std::make_shared<btesting::RecordingTelemetry>();
    btesting::LogCapture logs;
    auto clock = std::make_shared<WallClock>();
    auto engine = brain::create_mood_engine(store, telemetry, [c = clock] { return (*c)(); });

    const auto updated = engine->update(trace(), kChat, brain::MoodSignal{}).result();
    REQUIRE(updated.has_value());
    REQUIRE(updated->label() == core::MoodLabel::happy);
    REQUIRE(telemetry->mood_updates.at(static_cast<std::size_t>(core::MoodLabel::happy)).load() == 1);
    REQUIRE(telemetry->mood_updates.at(static_cast<std::size_t>(core::MoodLabel::neutral)).load() == 0);
    REQUIRE_FALSE(logs.line_containing(spdlog::level::debug, "label=happy").empty());
    /* The write moved the gauges to the state it stored. */
    REQUIRE(telemetry->mood_band.load() == static_cast<int>(core::MoodLabel::happy));
    REQUIRE(telemetry->mood_valence.load() > 0.0);

    (void)engine->state(trace(), kChat).result();
    REQUIRE(telemetry->mood_loads.load() == 2);
    /* The read told the gauges the same state again: one set per state, not one per load. */
    REQUIRE(telemetry->mood_sets.load() == 2);
}
