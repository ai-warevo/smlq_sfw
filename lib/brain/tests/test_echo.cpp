#include "brain/orchestrator.hpp"
#include "core/channel/events.hpp"

#include "testing.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <future>
#include <memory>
#include <mutex>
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
        const auto cap = this->cap;
        sub_msg = bus->subscribe<ch::SendMessageCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
            [cap](ch::SendMessageCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
                std::scoped_lock lk(cap->mu);
                cap->msgs.push_back(std::move(cmd));
                co_return;
            });
        sub_typing = bus->subscribe<ch::SendTypingCommand>(
            // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
            [cap](ch::SendTypingCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
                std::scoped_lock lk(cap->mu);
                cap->typing.push_back(std::move(cmd));
                co_return;
            });
    }

    [[nodiscard]] std::unique_ptr<Orchestrator> make_brain(std::chrono::milliseconds delay = std::chrono::milliseconds{
                                                               0}) {
        return std::make_unique<Orchestrator>(bus, telemetry, std::make_shared<btesting::FixedDelay>(delay), sleep,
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
    REQUIRE(r.cap->msgs.at(0).message.reply_to_message_id.value() == 5);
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
    auto brain = std::make_unique<Orchestrator>(r.bus, r.telemetry,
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

TEST_CASE("brain: stop() before start() is safe", "[brain][lifecycle]") {
    Rig r;
    auto brain = r.make_brain();
    brain->stop();
    SUCCEED();
}
