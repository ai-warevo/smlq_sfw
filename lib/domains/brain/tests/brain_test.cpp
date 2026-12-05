#include "brain/orchestrator.hpp"

#include <aw/tobus/transports/in_process_bus.hpp>
#include <catch2/catch_test_macros.hpp>

#include <memory>

namespace aw::smlq_sfw::brain {

/* create_orchestrator is the production wiring: NaturalEchoDelay, async_sleep and the real clock, the set the
   composition root must not name. Its contract is that it builds an orchestrator that participates in a real bus
   and shuts down cleanly; the delay policy's range is NaturalEchoDelay's own test, the echo path is test_echo's. */
TEST_CASE("brain: create_orchestrator wires the production set onto a real bus", "[brain]") {
    auto bus = std::make_shared<aw::tobus::InProcessBus>();
    auto orchestrator = create_orchestrator(bus, std::make_shared<core::ITelemetry>());
    REQUIRE(orchestrator != nullptr);

    orchestrator->start();
    /* A subscriber the factory's orchestrator did not cancel would make stop() wait forever; it returns. */
    orchestrator->stop();
    orchestrator->stop(); /* idempotent, as the contract promises */
    SUCCEED();
}

} // namespace aw::smlq_sfw::brain
