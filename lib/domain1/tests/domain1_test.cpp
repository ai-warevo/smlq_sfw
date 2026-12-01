#include "domain1/domain1.hpp"

#include <catch2/catch_test_macros.hpp>

TEST_CASE("domain1::greet formats message", "[domain1]") {
    REQUIRE(aw::smlq_sfw::domain1::greet("smlq_sfw") == "Hello from domain1, smlq_sfw!");
}
