#include "tg_channel_factory.hpp"

#include <ctre.hpp>
#include <catch2/catch_test_macros.hpp>

#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

/* Tests that do NOT require a real TDLib session or real updates. */

namespace {

constexpr int kTraceThreads = 8;
constexpr int kTraceIdsPerThread = 256;

/* One source shared by every thread: the mutex inside it is the only thing keeping the engine state consistent.
   Each thread writes into its own vector so the test itself has no shared mutable state. */
std::vector<std::vector<std::string>> generate_trace_ids_concurrently() {
    aw::smlq_sfw::channel_tg::RandomTraceIdSource source;
    std::vector<std::vector<std::string>> per_thread(kTraceThreads);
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

/* Every thread draws from the same source at once; without the guard inside it the engine state would interleave
   and hand out a repeated or malformed id. The format is the core::TraceId contract the production source promises:
   exactly 16 lowercase hex characters. */
TEST_CASE("channel_tg: random trace ids are unique and well-formed when generated from many threads",
          "[channel_tg][trace][concurrency]") {
    const auto per_thread = generate_trace_ids_concurrently();

    std::unordered_set<std::string> unique;
    for (const auto& ids : per_thread) {
        REQUIRE(ids.size() == kTraceIdsPerThread);
        for (const auto& id : ids) {
            REQUIRE(ctre::match<R"re([0-9a-f]{16})re">(id));
            unique.insert(id);
        }
    }
    /* 64 random bits per id: a collision is a corrupted engine, not bad luck (birthday bound ~1e-13). */
    REQUIRE(unique.size() == kTraceThreads * kTraceIdsPerThread);
}
