#include "net/http_client.hpp"

#include <catch2/catch_test_macros.hpp>

#include <type_traits>

namespace aw::smlq_sfw::net {

TEST_CASE("net: http client stub compiles", "[net]") {
    REQUIRE(std::is_default_constructible_v<HttpClient>);
}

} // namespace aw::smlq_sfw::net
