/** @file sse_reader_test.cpp SseReader: the event framing of a text/event-stream body — a line cut across reads, a
    CRLF split in two, a comment, a multi-line data, a keep-alive, events in order, and the byte ceiling */

#include "http/sse_reader.hpp"

#include "http/http_transport.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <optional>
#include <string>
#include <utility>

namespace aw::smlq_sfw::infra::http {

namespace {

constexpr std::size_t kRoomy = 1U << 20U;

/* The data of an event the REQUIRE above said is there. Empty for none, which the format cannot produce as an
   event: the reader hands out only events that carry a data line. */
std::string data_of(std::optional<std::string> event) {
    return event.has_value() ? std::move(*event) : std::string{};
}

} // namespace

TEST_CASE("http: an event is dispatched at its blank line and a cut line waits for its rest", "[http][sse]") {
    SseReader reader;
    REQUIRE(reader.feed("data: {\"a\":1}\n\n", kRoomy));
    CHECK(data_of(reader.next()) == R"({"a":1})");
    CHECK_FALSE(reader.next().has_value());

    SECTION("a line in three reads, a UTF-8 sequence split across two of them") {
        REQUIRE(reader.feed("dat", kRoomy));
        REQUIRE(reader.feed("a: при", kRoomy));
        CHECK_FALSE(reader.next().has_value());
        REQUIRE(reader.feed("вет\n\n", kRoomy));
        CHECK(data_of(reader.next()) == "привет");
    }

    SECTION("a CR that ends a read and the LF that starts the next one are one line end") {
        REQUIRE(reader.feed("data: hello\r", kRoomy));
        CHECK_FALSE(reader.next().has_value());
        REQUIRE(reader.feed("\n\r\n", kRoomy));
        CHECK(data_of(reader.next()) == "hello");
    }

    SECTION("a comment, a keep-alive and the fields nobody reads are no event") {
        REQUIRE(reader.feed(": keep-alive\n\nevent: message\nid: 7\nretry: 100\n\n", kRoomy));
        CHECK_FALSE(reader.next().has_value());
    }

    SECTION("several data lines are one event, joined with a newline, and one space after the colon is dropped") {
        REQUIRE(reader.feed("data: first\ndata:second\n\n", kRoomy));
        CHECK(data_of(reader.next()) == "first\nsecond");
    }

    SECTION("events in one read come out in order, each starting fresh") {
        REQUIRE(reader.feed("data: one\n\ndata: two\n\n", kRoomy));
        /* Two events read before either is looked at: the reader keeps the second while the first is taken. */
        const auto one = data_of(reader.next());
        const auto two = data_of(reader.next());
        CHECK(one == "one");
        CHECK(two == "two");
        CHECK_FALSE(reader.next().has_value());
    }
}

/* The ceiling is on what was fed, not on what is pending: the bytes of events already read count too. */
TEST_CASE("http: an event stream is bounded by the bytes fed, read or not", "[http][sse]") {
    SseReader reader;
    /* Fourteen bytes, exactly at the limit: accepted whole. */
    REQUIRE(reader.feed("data: 12345\n\n", 14));
    CHECK_FALSE(reader.feed("data: 678\n\n", 14));
    /* What was taken before the refusal is still readable. */
    CHECK(data_of(reader.next()) == "12345");
    REQUIRE(kMaxResponseBodyBytes == std::size_t{1} << 20);
}

} // namespace aw::smlq_sfw::infra::http
