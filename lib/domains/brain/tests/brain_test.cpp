#include "brain/orchestrator.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <chrono>
#include <future>
#include <memory>

namespace aw::smlq_sfw::brain {

/* create_orchestrator is the production wiring: NaturalEchoDelay, async_sleep and the real clock, the set the
   composition root must not name. Its contract is that it builds an orchestrator that participates in a real bus
   and shuts down cleanly; the delay policy's range is NaturalEchoDelay's own test, the echo path is test_echo's.
   What is observable from outside is what the echo puts on the bus: the typing indicator, which precedes the
   production delay, and the reply, which follows it — and a stop() that does not wait the delay out. */
TEST_CASE("brain: create_orchestrator wires the production set onto a real bus", "[brain]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    std::promise<void> typing_sent;
    std::atomic<int> replies{0};
    auto typing_sub = bus->subscribe<core::channel::SendTypingCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [&typing_sent](core::channel::SendTypingCommand) -> aw::tpl::threading::tasks::Task<void> {
            typing_sent.set_value();
            co_return;
        });
    auto reply_sub = bus->subscribe<core::channel::SendMessageCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [&replies](core::channel::SendMessageCommand) -> aw::tpl::threading::tasks::Task<void> {
            replies.fetch_add(1);
            co_return;
        });

    auto orchestrator = create_orchestrator(bus, std::make_shared<core::ITelemetry>());
    REQUIRE(orchestrator != nullptr);
    orchestrator->start();

    core::channel::MessageReceivedEvent evt;
    evt.trace_id = "0123456789abcdef";
    evt.message.chat_id = 100;
    evt.message.message_id = 1;
    evt.message.text = "ping";
    auto typed = typing_sent.get_future();
    bus->publish(evt);
    REQUIRE(typed.wait_for(std::chrono::seconds{2}) == std::future_status::ready);

    /* The echo is now parked in the production 1.5–3.0 s sleep. A stop() under a second means the real sleeper was
       cancelled, not waited out — and the handler is joined before stop() returns, so the reply it would have
       published can never arrive afterwards. */
    const auto t0 = std::chrono::steady_clock::now();
    orchestrator->stop();
    REQUIRE(std::chrono::steady_clock::now() - t0 < std::chrono::seconds{1});
    orchestrator->stop(); /* idempotent, as the contract promises */
    bus->drain().wait();
    REQUIRE(replies.load() == 0);
}

} // namespace aw::smlq_sfw::brain
