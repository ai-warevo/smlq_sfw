/** @file test_trace_id.cpp The trace-id format oracle; the random source under eight threads: unique, well-formed */

#include "core/trace_id.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

namespace aw::smlq_sfw::core {

namespace {

constexpr int kTraceThreads = 8;
constexpr int kTraceIdsPerThread = 256;

/* One source shared by every thread: the mutex inside it is the only thing keeping the engine state consistent.
   Each thread writes into its own vector so the test itself has no shared mutable state. */
std::vector<std::vector<TraceId>> generate_trace_ids_concurrently() {
    RandomTraceIdSource source;
    std::vector<std::vector<TraceId>> per_thread(kTraceThreads);
    std::vector<std::thread> threads;
    threads.reserve(kTraceThreads);
    for (auto& out : per_thread) {
        threads.emplace_back([&source, &out]() {
            out.reserve(kTraceIdsPerThread);
            for (int i = 0; i < kTraceIdsPerThread; ++i) {
                out.push_back(source());
            }
        });
    }
    for (auto& t : threads) {
        t.join();
    }
    return per_thread;
}

} // namespace

/* The oracle, against both sides: every well-formed value passes and each way to be malformed fails. It is what the
   tests below check a producer with, so a wrong oracle would pass a wrong producer — hence the literal cases. */
TEST_CASE("core: is_trace_id accepts exactly 16 lowercase hex characters", "[core][trace]") {
    REQUIRE(is_trace_id("0123456789abcdef"));
    REQUIRE(is_trace_id("0000000000000000"));
    REQUIRE(is_trace_id("ffffffffffffffff"));

    REQUIRE_FALSE(is_trace_id(""));
    REQUIRE_FALSE(is_trace_id("0123456789abcde"));   /* 15 */
    REQUIRE_FALSE(is_trace_id("0123456789abcdef0")); /* 17 */
    REQUIRE_FALSE(is_trace_id("0123456789ABCDEF"));  /* uppercase */
    REQUIRE_FALSE(is_trace_id("0123456789abcdeg"));  /* past 'f' */
    REQUIRE_FALSE(is_trace_id("0123456789abcde "));  /* a blank is not hex */
}

/* Every thread draws from the same source at once; without the guard inside it the engine state would interleave and
   hand out a repeated or malformed id. The format is the TraceId contract, checked with the oracle above. */
TEST_CASE("core: random trace ids are unique and well-formed when generated from many threads",
          "[core][trace][concurrency]") {
    const auto per_thread = generate_trace_ids_concurrently();

    std::unordered_set<TraceId> unique;
    for (const auto& ids : per_thread) {
        REQUIRE(ids.size() == kTraceIdsPerThread);
        for (const auto& id : ids) {
            REQUIRE(is_trace_id(id));
            unique.insert(id);
        }
    }
    /* 64 random bits per id: a collision is a corrupted engine, not bad luck (birthday bound ~1e-13). */
    REQUIRE(unique.size() == kTraceThreads * kTraceIdsPerThread);
}

/* What the tests' deterministic source hands out, pinned so a test that asserts on a trace id in a log line names the
   value from the contract rather than from reading the implementation. */
TEST_CASE("core: sequential trace ids count from 1 in the trace-id format", "[core][trace]") {
    SequentialTraceIdSource source;
    REQUIRE(source() == "0000000000000001");
    REQUIRE(source() == "0000000000000002");
    REQUIRE(source() == "0000000000000003");
    /* Ten is the first value with a letter, which is where a decimal formatter would print "10". */
    REQUIRE(SequentialTraceIdSource::for_index(10) == "000000000000000a");
    REQUIRE(SequentialTraceIdSource::for_index(255) == "00000000000000ff");
}

/* The channel takes its trace id through a std::function; make_trace_id_fn is what turns a non-copyable source into
   one, and every call must draw from the same source, not a copy of its initial state. */
TEST_CASE("core: make_trace_id_fn keeps one shared source behind the function", "[core][trace]") {
    auto fn = make_trace_id_fn(std::make_shared<SequentialTraceIdSource>());
    const auto copy = fn; /* std::function's copy shares the source */
    REQUIRE(fn() == "0000000000000001");
    REQUIRE(copy() == "0000000000000002");
    REQUIRE(fn() == "0000000000000003");
    REQUIRE(is_trace_id(make_random_trace_id_fn()()));
}

/* A source that returns anything but a TraceId is not a source: the concept is what keeps make_trace_id_fn from
   adapting, say, a std::string_view-returning lambda whose buffer dies with the call. A plain function pointer that
   returns TraceId is a source — the concept asks only that calling it yields a TraceId. */
TEST_CASE("core: TraceIdSource rejects a callable that does not return TraceId", "[core][trace]") {
    STATIC_REQUIRE(TraceIdSource<RandomTraceIdSource>);
    STATIC_REQUIRE(TraceIdSource<SequentialTraceIdSource>);
    STATIC_REQUIRE(TraceIdSource<TraceId (*)(void)>);
    STATIC_REQUIRE_FALSE(TraceIdSource<decltype([]() -> std::string_view { return "x"; })>);
    STATIC_REQUIRE_FALSE(TraceIdSource<decltype([](int) -> TraceId { return {}; })>);
}

} // namespace aw::smlq_sfw::core
