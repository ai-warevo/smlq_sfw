#include "brain/orchestrator.hpp"
#include "core/channel/events.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace ch = aw::smlq_sfw::core::channel;
using aw::smlq_sfw::brain::Orchestrator;

namespace {

struct CountingTelemetry final : aw::smlq_sfw::core::ITelemetry {
    std::atomic<int> observed{0};
    void observe_processing(std::chrono::duration<double> elapsed) override {
        if (elapsed > std::chrono::seconds(1)) ++observed; /* the echo's own 1.5-3s delay is inside the window */
    }
};

struct Capture {
    std::mutex mu;
    std::vector<ch::SendMessageCommand> msgs;
    std::vector<ch::SendTypingCommand> typing;
};

template <typename Pred>
bool wait_for(Pred pred, std::chrono::milliseconds timeout = std::chrono::milliseconds(6000)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    while (std::chrono::steady_clock::now() < deadline) {
        if (pred()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return pred();
}

} // namespace

TEST_CASE("brain: orchestrator echoes with typing indicator and reply_to", "[brain][echo]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto cap = std::make_shared<Capture>();

    auto sub_msg = bus->subscribe<ch::SendMessageCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [cap](ch::SendMessageCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
            std::scoped_lock lk(cap->mu);
            cap->msgs.push_back(std::move(cmd));
            co_return;
        });
    auto sub_typing = bus->subscribe<ch::SendTypingCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [cap](ch::SendTypingCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
            std::scoped_lock lk(cap->mu);
            cap->typing.push_back(std::move(cmd));
            co_return;
        });

    auto telemetry = std::make_shared<CountingTelemetry>();
    Orchestrator brain(bus, telemetry);
    brain.start();

    ch::MessageReceivedEvent evt;
    evt.trace_id = "0123456789abcdef";
    evt.message.chat_id = 77;
    evt.message.message_id = 5;
    evt.message.text = "hello";
    bus->publish(evt);

    /* Orchestrator sleeps 1.5–3.0s before replying */
    REQUIRE(wait_for([&] {
        std::scoped_lock lk(cap->mu);
        return !cap->msgs.empty();
    }));

    {
        std::scoped_lock lk(cap->mu);
        REQUIRE(cap->typing.size() == 1);
        REQUIRE(cap->typing.at(0).chat_id == 77);
        REQUIRE(cap->typing.at(0).trace_id == "0123456789abcdef");
        REQUIRE(cap->msgs.size() == 1);
        REQUIRE(cap->msgs.at(0).message.text == "Echo: hello");
        REQUIRE(cap->msgs.at(0).message.chat_id == 77);
        REQUIRE(cap->msgs.at(0).message.reply_to_message_id.value() == 5);
        REQUIRE(cap->msgs.at(0).trace_id == "0123456789abcdef");
    }
    REQUIRE(telemetry->observed == 1);

    brain.stop();
    bus->drain().wait();
}

TEST_CASE("brain: stop() unsubscribes, later events are ignored", "[brain][lifecycle]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto cap = std::make_shared<Capture>();
    auto sub = bus->subscribe<ch::SendTypingCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [cap](ch::SendTypingCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
            std::scoped_lock lk(cap->mu);
            cap->typing.push_back(std::move(cmd));
            co_return;
        });

    Orchestrator brain(bus);
    brain.start();
    brain.stop();

    ch::MessageReceivedEvent evt;
    evt.trace_id = "0123456789abcdef";
    evt.message.chat_id = 1;
    evt.message.text = "ignored";
    bus->publish(evt);
    bus->drain().wait();

    std::scoped_lock lk(cap->mu);
    REQUIRE(cap->typing.empty());
}

TEST_CASE("brain: stop() before start() is safe", "[brain][lifecycle]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    Orchestrator brain(bus);
    brain.stop();
    SUCCEED();
}
