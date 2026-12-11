/** @file test_deferred_tick.cpp The due tick: one resumed turn per chat, the rows a newer message superseded or an age
    expired, the store failures that keep the queue, and the loop's one-minute shape */

#include "deferred_fixture.hpp"
#include "turn/deferred_scheduler.hpp"

#include <catch2/catch_test_macros.hpp>
#include <fmt/core.h>

#include <aw/tpl/threading/cancellation_token_source.hpp>
#include <aw/tpl/threading/tasks/spawn.hpp>
#include <aw/tpl/threading/tasks/task_group.hpp>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dfix = aw::smlq_sfw::brain::testing::deferred;
namespace btesting = aw::smlq_sfw::brain::testing;
namespace brain = aw::smlq_sfw::brain;
namespace core = aw::smlq_sfw::core;
namespace events = aw::smlq_sfw::core::events;
namespace tasks = aw::tpl::threading::tasks;

using dfix::kChat;
using dfix::kMorningDay;
using dfix::kNightDay;
using dfix::kSender;
using dfix::queued;
using dfix::Rig;
using dfix::stored;
using dfix::ts;
using dfix::wait_for;

TEST_CASE("brain: a stored row is resumed by the first tick and leaves no duplicate",
          "[brain][deferred][RULE-BRAIN-05][E2E-BRAIN-12]") {
    Rig r;
    btesting::LogCapture log;
    const auto received = btesting::utc_at(kNightDay, 23, 50);
    r.deferred->rows = {queued(kChat, 10, "спокойной ночи", received, btesting::utc_at(kMorningDay, 8, 0))};
    r.store->history = {stored(10, "спокойной ночи", core::MessageDirection::incoming, received)};
    auto scheduler = r.make_scheduler(core::PresenceConfig{}, btesting::utc_at(kMorningDay, 8, 0));

    REQUIRE(wait_for(scheduler->tick(core::SequentialTraceIdSource::for_index(7),
                                     btesting::utc_at(kMorningDay, 8, 0))) == nullptr);
    r.bus->drain().wait();

    {
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->turns.size() == 1);
        const auto& turn = r.cap->turns.at(0);
        REQUIRE(turn.trigger == events::TurnTrigger::deferred);
        REQUIRE(turn.chat_id == kChat);
        REQUIRE(turn.sequence == 10);
        /* A resumed turn is a new turn, so its trace is the tick's own source, not the one the gate stored. */
        REQUIRE(turn.trace_id == core::SequentialTraceIdSource::for_index(1));
        REQUIRE(turn.messages.size() == 1);
        REQUIRE(turn.messages.at(0).chat_id == kChat);
        REQUIRE(turn.messages.at(0).message_id == 10);
        REQUIRE(turn.messages.at(0).sender_user_id == kSender);
        REQUIRE(turn.messages.at(0).received_at == ts(received));
        REQUIRE(turn.messages.at(0).text == "спокойной ночи");
    }
    {
        std::scoped_lock lock(r.deferred->mu);
        REQUIRE(r.deferred->rows.empty());
        REQUIRE(r.deferred->removed.size() == 1);
    }
    REQUIRE(r.telemetry->deferred_statuses.at(static_cast<std::size_t>(core::DeferredStatus::resumed)).load() == 1);
    REQUIRE(r.telemetry->deferred_pending.load() == 0);
    const auto line = log.line_containing(spdlog::level::info, "deferred: resumed");
    REQUIRE(!line.empty());
    REQUIRE(line.contains("chat_id=424242"));
    REQUIRE(line.contains("due_at="));
    REQUIRE_FALSE(line.contains("спокойной ночи"));

    /* Nothing left to resume, so the next pass publishes nothing and counts nothing. */
    REQUIRE(wait_for(scheduler->tick(core::SequentialTraceIdSource::for_index(8),
                                     btesting::utc_at(kMorningDay, 8, 1))) == nullptr);
    r.bus->drain().wait();
    {
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->turns.size() == 1);
    }
    REQUIRE(r.telemetry->deferred_statuses.at(static_cast<std::size_t>(core::DeferredStatus::resumed)).load() == 1);
}

/* A burst is one turn: the rows of a chat are grouped, their messages kept in the order they were said, and two chats
   that woke together are two turns — one lane, one reply each. */

TEST_CASE("brain: the due rows are one turn per chat, in the order they were said", "[brain][deferred]") {
    Rig r;
    const auto due = btesting::utc_at(kMorningDay, 8, 0);
    const auto received = btesting::utc_at(kNightDay, 23, 50);
    r.deferred->rows = {queued(kChat, 10, "привет", received, due),
                        queued(kChat, 11, "как дела", received + std::chrono::seconds{60}, due),
                        queued(555, 20, "ау", received, due)};
    r.store->history = {stored(11, "как дела", core::MessageDirection::incoming, received)};
    auto scheduler = r.make_scheduler(core::PresenceConfig{}, due);

    REQUIRE(wait_for(scheduler->tick(core::SequentialTraceIdSource::for_index(7), due)) == nullptr);
    r.bus->drain().wait();

    std::scoped_lock lock(r.cap->mu);
    REQUIRE(r.cap->turns.size() == 2);
    std::ranges::sort(r.cap->turns, {}, &events::TurnRequestEvent::chat_id);
    REQUIRE(r.cap->turns.at(0).chat_id == 555);
    REQUIRE(r.cap->turns.at(0).messages.size() == 1);
    REQUIRE(r.cap->turns.at(1).chat_id == kChat);
    REQUIRE(r.cap->turns.at(1).messages.size() == 2);
    REQUIRE(r.cap->turns.at(1).messages.at(0).message_id == 10);
    REQUIRE(r.cap->turns.at(1).messages.at(1).message_id == 11);
    REQUIRE(r.cap->turns.at(1).sequence == 11);
    REQUIRE(r.telemetry->deferred_statuses.at(static_cast<std::size_t>(core::DeferredStatus::resumed)).load() == 3);
}

/* A newer message of the chat makes the queued answer stale, whether he said it while she was awake or she already
   answered it: the queued turn would answer twice, so the row is dropped instead. */

TEST_CASE("brain: a newer message makes the queued turn stale", "[brain][deferred][RULE-BRAIN-05]") {
    Rig r;
    const auto due = btesting::utc_at(kMorningDay, 8, 0);
    const auto received = btesting::utc_at(kNightDay, 23, 50);
    auto scheduler = r.make_scheduler(core::PresenceConfig{}, btesting::utc_at(kMorningDay, 8, 2));

    SECTION("a later message of his, answered while awake") {
        r.deferred->rows = {queued(kChat, 10, "спокойной ночи", received, due)};
        r.store->history = {
            stored(11, "доброе утро", core::MessageDirection::incoming, btesting::utc_at(kMorningDay, 8, 1)),
            stored(10, "спокойной ночи", core::MessageDirection::incoming, received)};
        REQUIRE(wait_for(scheduler->tick(core::SequentialTraceIdSource::for_index(7),
                                         btesting::utc_at(kMorningDay, 8, 2))) == nullptr);
        r.bus->drain().wait();
        REQUIRE(r.sent() == 0);
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->turns.empty());
        REQUIRE(r.telemetry->deferred_statuses.at(static_cast<std::size_t>(core::DeferredStatus::superseded)).load() ==
                1);
        std::scoped_lock rows_lock(r.deferred->mu);
        REQUIRE(r.deferred->rows.empty());
    }
    SECTION("her reply after it") {
        r.deferred->rows = {queued(kChat, 10, "спокойной ночи", received, due)};
        r.store->history = {stored(11, "и тебе", core::MessageDirection::outgoing, btesting::utc_at(kMorningDay, 8, 1)),
                            stored(10, "спокойной ночи", core::MessageDirection::incoming, received)};
        REQUIRE(wait_for(scheduler->tick(core::SequentialTraceIdSource::for_index(7),
                                         btesting::utc_at(kMorningDay, 8, 2))) == nullptr);
        r.bus->drain().wait();
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->turns.empty());
        REQUIRE(r.telemetry->deferred_statuses.at(static_cast<std::size_t>(core::DeferredStatus::superseded)).load() ==
                1);
    }
}

/* A queued message is not kept forever: past `presence.deferred_max_age_hours` the tick drops it rather than answering
   yesterday's greeting, and the bound is half-open — an age exactly at it still resumes. */

TEST_CASE("brain: a row past its max age expires instead of resuming", "[brain][deferred][RULE-BRAIN-05]") {
    Rig r;
    const auto now = btesting::utc_at(kMorningDay, 10, 0);
    auto presence = core::PresenceConfig{};
    presence.deferred_max_age_hours = 12;
    auto scheduler = r.make_scheduler(presence, now);

    SECTION("thirteen hours old") {
        const auto received = btesting::utc_at(kNightDay, 21, 0);
        r.deferred->rows = {queued(kChat, 10, "старое", received, now)};
        r.store->history = {stored(10, "старое", core::MessageDirection::incoming, received)};
        REQUIRE(wait_for(scheduler->tick(core::SequentialTraceIdSource::for_index(7), now)) == nullptr);
        r.bus->drain().wait();
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->turns.empty());
        REQUIRE(r.telemetry->deferred_statuses.at(static_cast<std::size_t>(core::DeferredStatus::expired)).load() == 1);
        std::scoped_lock rows_lock(r.deferred->mu);
        REQUIRE(r.deferred->rows.empty());
    }
    SECTION("exactly twelve hours old is still resumed") {
        const auto received = btesting::utc_at(kNightDay, 22, 0);
        r.deferred->rows = {queued(kChat, 10, "ещё в срок", received, now)};
        r.store->history = {stored(10, "ещё в срок", core::MessageDirection::incoming, received)};
        REQUIRE(wait_for(scheduler->tick(core::SequentialTraceIdSource::for_index(7), now)) == nullptr);
        r.bus->drain().wait();
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->turns.size() == 1);
        REQUIRE(r.telemetry->deferred_statuses.at(static_cast<std::size_t>(core::DeferredStatus::expired)).load() == 0);
    }
}

/* A queue that cannot be read or cleared publishes nothing and keeps its rows: deciding a publish on a queue that did
   not move is how a turn is answered twice. */

TEST_CASE("brain: a store failure keeps the row and publishes nothing", "[brain][deferred]") {
    Rig r;
    const auto now = btesting::utc_at(kMorningDay, 8, 0);
    const auto received = btesting::utc_at(kNightDay, 23, 50);
    auto scheduler = r.make_scheduler(core::PresenceConfig{}, now);

    SECTION("the due read fails") {
        r.deferred->rows = {queued(kChat, 10, "привет", received, now)};
        r.deferred->due_failure = core::ErrorCode::deferred_turn_store_failed;
        REQUIRE(wait_for(scheduler->tick(core::SequentialTraceIdSource::for_index(7), now)) == nullptr);
        r.bus->drain().wait();
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->turns.empty());
        REQUIRE(r.telemetry->deferred_statuses.at(static_cast<std::size_t>(core::DeferredStatus::failed)).load() == 1);
        std::scoped_lock rows_lock(r.deferred->mu);
        REQUIRE(r.deferred->rows.size() == 1);
    }
    SECTION("the delete fails after the row was read") {
        r.deferred->rows = {queued(kChat, 10, "привет", received, now)};
        r.store->history = {stored(10, "привет", core::MessageDirection::incoming, received)};
        r.deferred->remove_failure = core::ErrorCode::deferred_turn_store_failed;
        REQUIRE(wait_for(scheduler->tick(core::SequentialTraceIdSource::for_index(7), now)) == nullptr);
        r.bus->drain().wait();
        std::scoped_lock lock(r.cap->mu);
        REQUIRE(r.cap->turns.empty());
        REQUIRE(r.telemetry->deferred_statuses.at(static_cast<std::size_t>(core::DeferredStatus::failed)).load() == 1);
        std::scoped_lock rows_lock(r.deferred->mu);
        REQUIRE(r.deferred->rows.size() == 1);
    }
}

/* The loop's own shape: a read at start — a restart must resume what the previous process left — then a minute between
   reads, and a cancellation that ends it. */

TEST_CASE("brain: the tick loop reads at start and waits a minute between passes", "[brain][deferred]") {
    struct SleepThenCancel {
        std::shared_ptr<std::vector<std::chrono::milliseconds>> asked =
            std::make_shared<std::vector<std::chrono::milliseconds>>();
        aw::tpl::threading::CancellationTokenSource* cancel = nullptr;

        [[nodiscard]] aw::tpl::threading::tasks::detail::CancelableSleepAwaiter
        operator()(std::chrono::milliseconds delay, aw::tpl::threading::CancellationToken token) const {
            asked->push_back(delay);
            cancel->cancel();
            return {std::chrono::milliseconds{0}, token};
        }
    };

    Rig r;
    btesting::RecordingSleep sleep;
    aw::tpl::threading::CancellationTokenSource cancel;
    SleepThenCancel sleeper;
    sleeper.cancel = &cancel;
    auto scheduler = brain::create_deferred_turn_scheduler(
        r.bus, r.deferred, r.store, r.telemetry, core::PresenceConfig{},
        [] { return btesting::utc_at(kMorningDay, 8, 0); },
        core::make_trace_id_fn(std::make_shared<core::SequentialTraceIdSource>()), sleeper);

    tasks::TaskGroup group;
    std::exception_ptr error;
    tasks::co_spawn(group, scheduler->run(cancel.token()), [&error](std::exception_ptr ep) { error = ep; });
    group.wait();
    REQUIRE(!error);
    std::scoped_lock lock(r.deferred->mu);
    REQUIRE(sleeper.asked->size() == 1);
    REQUIRE(sleeper.asked->at(0) == brain::kDeferredTick);
    REQUIRE(r.deferred->due_calls >= 1);
}
