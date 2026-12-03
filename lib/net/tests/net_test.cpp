#include "net/http_client.hpp"

#include <catch2/catch_test_macros.hpp>

namespace aw::smlq_sfw::net {

TEST_CASE("net: http client stub compiles", "[net]") {
    HttpClient client;
    SUCCEED();
}

} // namespace aw::smlq_sfw::net
