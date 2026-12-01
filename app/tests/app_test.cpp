#include "app/app.hpp"

#include <array>
#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <memory>
#include <string>

#include <aw/tobus/tobus.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

TEST_CASE("app::run executes successfully with default arguments", "[app]") {
    std::string prog = "smlq_sfw";
    std::array<char*, 1> argv{prog.data()};

    const int rc = aw::smlq_sfw::app::run(static_cast<int>(argv.size()), argv);
    REQUIRE(rc == 0);
}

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
