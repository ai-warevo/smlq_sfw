/** @file response_body_cap_test.cpp the 1 MiB ceiling: what fits is appended, what crosses it is refused whole */

/* The cap has no socket to be tested through: it is the pure function libcurl's write callback calls, and this is
   its boundary. The transport's own failure path (a short write -> CURLE_WRITE_ERROR -> http_unavailable) is the
   libcurl contract, not something this tree can script. */

#include "response_body_cap.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>

namespace aw::smlq_sfw::infra::http {

/* Pins the ceiling docs/ARCHITECTURE.md § Event Flow states: "the body is capped at 1 MiB after transparent
   decompression". It is enforced by a short write — the only failure signal libcurl takes from a write callback,
   which it turns into CURLE_WRITE_ERROR and the transport into http_unavailable, and the caller into its own code.
   "At" is allowed: the cap is on the size, not on the chunk that reaches it. Change both, in one commit. */
TEST_CASE("http: the response body ceiling accepts what fits and refuses what crosses it", "[http]") {
    REQUIRE(kMaxResponseBodyBytes == std::size_t{1} << 20);
    constexpr std::size_t limit = 8;
    std::string body;
    CHECK(append_capped(body, "12345", 5, limit) == 5); /* under */
    CHECK(body == "12345");
    CHECK(append_capped(body, "678", 3, limit) == 3); /* exactly at */
    CHECK(body == "12345678");
    CHECK(append_capped(body, "9", 1, limit) == 0); /* over: refused whole, not truncated */
    CHECK(body == "12345678");
}

} // namespace aw::smlq_sfw::infra::http
