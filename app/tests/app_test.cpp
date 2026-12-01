#include "app.hpp"

#include <array>
#include <catch2/catch_test_macros.hpp>
#include <string>

TEST_CASE("app::run executes successfully with default arguments", "[app]") {
    std::string prog = "smlq_sfw";
    std::array<char*, 1> argv{prog.data()};

    const int rc = aw::smlq_sfw::app::run(static_cast<int>(argv.size()), argv);
    REQUIRE(rc == 0);
}
