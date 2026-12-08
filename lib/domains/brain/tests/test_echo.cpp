/** @file test_echo.cpp the rule, the processing-time observation, 1000-message contention */

#include "brain/orchestrator.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/trace_id.hpp"

#include "testing.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <fmt/core.h>
#include <future>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <utility>
#include <vector>

namespace ch = aw::smlq_sfw::core::channel;
using aw::smlq_sfw::brain::Orchestrator;
namespace btesting = aw::smlq_sfw::brain::testing;

namespace {

struct CountingTelemetry final : aw::smlq_sfw::core::ITelemetry {
    std::atomic<int> observed{0};
    std::chrono::duration<double> last{};
    std::promise<void> completed;
    void observe_processing(std::chrono::duration<double> elapsed) override {
        last = elapsed;
        ++observed;
        completed.set_value();
    }
};

struct Capture {
    std::mutex mu;
    std::vector<ch::SendMessageCommand> msgs;
    std::vector<ch::SendTypingCommand> typing;
};

/* The production graph with every real-time element replaced: zero delay, no suspension, a hand-advanced clock. */
struct Rig {
    std::shared_ptr<aw::tobus::InProcessBus> bus = std::make_shared<aw::tobus::InProcessBus>();
    std::shared_ptr<Capture> cap = std::make_shared<Capture>();
    std::shared_ptr<CountingTelemetry> telemetry = std::make_shared<CountingTelemetry>();
    std::shared_ptr<btesting::FakeClock> clock = std::make_shared<btesting::FakeClock>();
    btesting::RecordingSleep sleep;
    aw::tobus::Subscription sub_msg;
    aw::tobus::Subscription sub_typing;

    Rig() {
        /* A copy, not this: the handlers outlive the Rig that subscribed them. */
        const auto capture = cap;
        sub_msg = bus->subscribe<ch::SendMessageCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [capture](ch::SendMessageCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
                std::scoped_lock lk(capture->mu);
                capture->msgs.push_back(std::move(cmd));
                co_return;
            });
        sub_typing = bus->subscribe<ch::SendTypingCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
            [capture](ch::SendTypingCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
                std::scoped_lock lk(capture->mu);
                capture->typing.push_back(std::move(cmd));
                co_return;
            });
    }

    [[nodiscard]] std::unique_ptr<Orchestrator> make_brain(std::chrono::milliseconds delay = std::chrono::milliseconds{
                                                               0}) const {
        return btesting::make_echo_orchestrator(bus, telemetry, std::make_shared<btesting::FixedDelay>(delay), sleep,
                                                [c = clock]() { return c->t; });
    }

    /* Bus drain does not join the spawned echo; stop() cancels it. Wait for its observation before shutdown. */
    void publish_and_settle(Orchestrator& brain, ch::MessageReceivedEvent evt) const {
        auto completed = telemetry->completed.get_future();
        bus->publish(std::move(evt));
        REQUIRE(completed.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
        brain.stop();
    }
};

ch::MessageReceivedEvent ping() {
    ch::MessageReceivedEvent evt;
    evt.trace_id = "0123456789abcdef";
    evt.message.chat_id = 77;
    evt.message.message_id = 5;
    evt.message.text = "hello";
    return evt;
}

} // namespace

TEST_CASE("brain: orchestrator echoes with typing indicator and reply_to", "[brain][echo]") {
    Rig r;
    auto brain = r.make_brain();
    brain->start();
    r.publish_and_settle(*brain, ping());

    std::scoped_lock lk(r.cap->mu);
    REQUIRE(r.cap->typing.size() == 1);
    REQUIRE(r.cap->typing.at(0).chat_id == 77);
    REQUIRE(r.cap->typing.at(0).trace_id == "0123456789abcdef");
    REQUIRE(r.cap->msgs.size() == 1);
    REQUIRE(r.cap->msgs.at(0).message.text == "Echo: hello");
    REQUIRE(r.cap->msgs.at(0).message.chat_id == 77);
    REQUIRE(r.cap->msgs.at(0).message.reply_to_message_id == 5); /* an empty optional fails too */
    REQUIRE(r.cap->msgs.at(0).trace_id == "0123456789abcdef");
    REQUIRE(r.telemetry->observed == 1);
}

/* The delay is the policy's decision, not the handler's: whatever pick() returns is exactly what is slept. */
TEST_CASE("brain: echo sleeps for the delay the injected policy picks", "[brain][echo]") {
    Rig r;
    auto brain = r.make_brain(std::chrono::milliseconds{4242});
    brain->start();
    r.publish_and_settle(*brain, ping());

    REQUIRE(*r.sleep.asked == std::vector<std::chrono::milliseconds>{std::chrono::milliseconds{4242}});
}

/* Processing time is measured on the injected clock, so the observation is the test's to assert. */
TEST_CASE("brain: processing time is observed on the injected clock", "[brain][echo]") {
    Rig r;
    auto brain = btesting::make_echo_orchestrator(r.bus, r.telemetry,
                                                  std::make_shared<btesting::FixedDelay>(std::chrono::milliseconds{0}),
                                                  r.sleep, [clock = r.clock]() {
                                                      const auto before = clock->t;
                                                      clock->advance(std::chrono::milliseconds{125});
                                                      return before;
                                                  });
    brain->start();

    r.publish_and_settle(*brain, ping());
    REQUIRE(r.telemetry->observed == 1);
    REQUIRE(r.telemetry->last == std::chrono::duration<double>{0.125});
}

TEST_CASE("brain: the production delay policy stays inside the documented range", "[brain][echo]") {
    aw::smlq_sfw::brain::NaturalEchoDelay policy;
    bool saw_low = false;
    bool saw_high = false;
    for (int i = 0; i < 2000; ++i) {
        const auto d = policy.pick();
        REQUIRE(d >= std::chrono::milliseconds{1500});
        REQUIRE(d <= std::chrono::milliseconds{3000});
        if (d < std::chrono::milliseconds{1600}) saw_low = true;
        if (d > std::chrono::milliseconds{2900}) saw_high = true;
    }
    /* Uniform over the range, not stuck on one value. */
    REQUIRE(saw_low);
    REQUIRE(saw_high);
}

/* Every delivery is its own pool task (the tobus dispatcher spawns one per subscriber), so a burst of publishes
   from one thread has many enqueue callbacks racing for the runner's mutex while the lane walks them one chat at a
   time. With the production policy in the slot its engine is the shared state under test: this is the race the old
   function-local static lost. The runner's bounds are raised out of the way — 1000 chats, one message each — because
   this test is about contention, not the budget; the bounds have their own test in test_lane_limits. The no-op
   telemetry is deliberate: the recording one in this file is single-shot. */
TEST_CASE("brain: 1000 messages published back-to-back all echo under the production delay policy",
          "[brain][echo][concurrency]") {
    constexpr int kMessages = 1000;
    Rig r;
    auto brain = btesting::make_echo_orchestrator(
        r.bus, std::make_shared<aw::smlq_sfw::core::ITelemetry>(),
        std::make_shared<aw::smlq_sfw::brain::NaturalEchoDelay>(), r.sleep, [c = r.clock]() { return c->t; },
        aw::smlq_sfw::brain::HandlerLimits{.max_inflight = 1000, .max_waiting_chats = 1000});
    brain->start();
    /* Trace ids from core's sequential source, keyed by the message's own number, so each reply can be paired
       with its request; for_index takes a uint, and i is a non-negative int, hence the one explicit widening. */
    for (int i = 1; i <= kMessages; ++i) {
        ch::MessageReceivedEvent evt;
        evt.trace_id = aw::smlq_sfw::core::SequentialTraceIdSource::for_index(static_cast<std::uint64_t>(i));
        evt.message.chat_id = i;
        evt.message.message_id = i;
        evt.message.text = fmt::format("m{}", i);
        r.bus->publish(std::move(evt));
    }

    /* bus->drain() joins the subscribers, not the echoes they spawned: wait for the replies themselves. */
    const auto replied = [&]() {
        std::scoped_lock lk(r.cap->mu);
        return r.cap->msgs.size();
    };
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
    while (replied() < kMessages && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(std::chrono::milliseconds{1});
    }
    brain->stop(); /* joins every echo and the delivery of its reply */

    std::set<std::pair<std::string, std::string>> seen;
    std::vector<std::chrono::milliseconds> asked;
    std::size_t typing_count = 0;
    std::size_t reply_count = 0;
    {
        std::scoped_lock lk(r.cap->mu, *r.sleep.mu);
        typing_count = r.cap->typing.size();
        reply_count = r.cap->msgs.size();
        for (const auto& cmd : r.cap->msgs) {
            seen.emplace(cmd.trace_id, cmd.message.text);
        }
        asked = *r.sleep.asked;
    }
    REQUIRE(typing_count == kMessages);
    REQUIRE(reply_count == kMessages);
    std::set<std::pair<std::string, std::string>> expected;
    for (int i = 1; i <= kMessages; ++i) {
        expected.emplace(aw::smlq_sfw::core::SequentialTraceIdSource::for_index(static_cast<std::uint64_t>(i)),
                         fmt::format("Echo: m{}", i));
    }
    /* Every reply carries its own request's trace: nothing was crossed or duplicated under contention. */
    REQUIRE(seen == expected);
    REQUIRE(asked.size() == kMessages);
    REQUIRE(std::ranges::all_of(asked, [](std::chrono::milliseconds d) {
        return d >= std::chrono::milliseconds{1500} && d <= std::chrono::milliseconds{3000};
    }));
}

TEST_CASE("brain: stop() unsubscribes, later events are ignored", "[brain][lifecycle]") {
    Rig r;
    auto brain = r.make_brain();
    brain->start();
    brain->stop();

    ch::MessageReceivedEvent evt;
    evt.trace_id = "0123456789abcdef";
    evt.message.chat_id = 1;
    evt.message.text = "ignored";
    r.bus->publish(std::move(evt));
    r.bus->drain().wait();

    std::scoped_lock lk(r.cap->mu);
    REQUIRE(r.cap->typing.empty());
    REQUIRE(r.cap->msgs.empty());
}

/* stop() on a never-started orchestrator is a no-op, not a shutdown: the start() that follows still wires the
   handlers and a message is echoed. The composition root never does this in that order, but every orchestrator that
   is built and destroyed without start() (a test's, a graph whose channel failed first) goes through this path. */
TEST_CASE("brain: stop() before start() is a no-op: a later start() still echoes", "[brain][lifecycle]") {
    Rig r;
    auto brain = r.make_brain();
    brain->stop();
    brain->start();
    r.publish_and_settle(*brain, ping());

    std::scoped_lock lk(r.cap->mu);
    REQUIRE(r.cap->typing.size() == 1);
    REQUIRE(r.cap->msgs.size() == 1);
}
