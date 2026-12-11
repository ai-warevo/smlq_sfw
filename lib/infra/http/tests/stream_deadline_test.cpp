/** @file stream_deadline_test.cpp the transport's decision between a stream's two deadlines: the first chunk has
    its own longer bound, every later one only the gap, and a deadline of zero is none */

#include "stream_deadline.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>

namespace aw::smlq_sfw::infra::http {

using namespace std::chrono_literals;

TEST_CASE("http: a stream is cut by the first-chunk deadline before its first piece and by the idle one after",
          "[http][stream]") {
    constexpr auto first = 30000ms;
    constexpr auto idle = 20000ms;
    SECTION("nothing has arrived: only the time since the start counts") {
        CHECK(stream_deadline(29999ms, 0ms, false, first, idle) == StreamDeadline::none);
        CHECK(stream_deadline(30000ms, 0ms, false, first, idle) == StreamDeadline::first_chunk);
        /* A long silence before the first piece is still the first chunk's bound, not the idle one. */
        CHECK(stream_deadline(19999ms, 19999ms, false, first, idle) == StreamDeadline::none);
    }
    SECTION("after the first piece: only the gap since the last one counts") {
        CHECK(stream_deadline(119999ms, 19999ms, true, first, idle) == StreamDeadline::none);
        CHECK(stream_deadline(30001ms, 20000ms, true, first, idle) == StreamDeadline::idle);
        CHECK(stream_deadline(30000ms, 0ms, true, first, idle) == StreamDeadline::none);
    }
    SECTION("a deadline of zero is no deadline") {
        CHECK(stream_deadline(3600000ms, 0ms, false, 0ms, idle) == StreamDeadline::none);
        CHECK(stream_deadline(3600000ms, 3600000ms, true, first, 0ms) == StreamDeadline::none);
    }
}

} // namespace aw::smlq_sfw::infra::http
