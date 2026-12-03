#include "app/app.hpp"

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>

#include <aw/tobus/tobus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

/*
 * app::run is an infinite loop terminated only by signal;
 * real integration testing would require signal injection or timeout wrapper.
 * This test suite tests tobus wiring instead.
 */

TEST_CASE("InProcessBus publish, subscribe, and drain work", "[tobus]") {
    struct TestEvent {
        int value = 0;
    };

    aw::tobus::InProcessBus bus;
    auto received = std::make_shared<std::atomic<int>>(0);

    auto sub = bus.subscribe<TestEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines)
        [received_ptr = received](TestEvent event) -> aw::tpl::threading::tasks::Task<void> {
            received_ptr->store(event.value, std::memory_order_release);
            co_return;
        });

    bus.publish(TestEvent{42});
    bus.drain().wait();

    REQUIRE(received->load(std::memory_order_acquire) == 42);
}
