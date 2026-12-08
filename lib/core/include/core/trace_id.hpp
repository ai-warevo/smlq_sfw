/** @file trace_id.hpp The trace-id sources (random for production, sequential for tests) and is_trace_id, the
    format oracle */

#ifndef CORE_TRACE_ID_HPP
#define CORE_TRACE_ID_HPP

#include "core/types.hpp"

#include <ctre.hpp>
#include <fmt/core.h>

#include <concepts>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <random>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::core {

/* TraceId is an alias of std::string, so the format the documentation promises — exactly 16 lowercase hexadecimal
   characters — is not something the type can enforce. It is enforced here instead, at the sources: every trace id
   in the process comes out of a TraceIdSource below, and a test asserts the format of what each one produces. A
   trace id is never read from config, the bus or the network, so there is no second door to guard. */

/* The oracle for the format. Tests use it to check a producer; nothing in production needs to re-check a value
   that already came from a source. */
[[nodiscard]] constexpr bool is_trace_id(std::string_view value) noexcept {
    return ctre::match<R"re([0-9a-f]{16})re">(value);
}

/* A trace-id source: callable with no arguments, returns one well-formed TraceId per call. */
template <class T>
concept TraceIdSource = requires(T source) {
    { source() } -> std::same_as<TraceId>;
};

/* Production source: 16 random lowercase hex characters, i.e. the 64 random bits of one draw, formatted. One
   engine per instance behind a mutex: std::mt19937_64 is not thread-safe, and a trace-id source is exactly what
   gets reused from a pool thread. */
class RandomTraceIdSource {
public:
    TraceId operator()() {
        std::scoped_lock lock(mutex_);
        return fmt::format("{:016x}", dist_(gen_));
    }

private:
    std::mutex mutex_;
    std::mt19937_64 gen_{std::random_device{}()};
    std::uniform_int_distribution<std::uint64_t> dist_;
};

/* Deterministic source for tests: 0000000000000001, 0000000000000002, … in call order. Not thread-safe — a test
   that draws from several threads at once wants RandomTraceIdSource, which is the one with the mutex. A test that
   builds its inputs before the run calls for_index(n) directly: the same format, keyed by a number it already has. */
class SequentialTraceIdSource {
public:
    TraceId operator()() { return for_index(++count_); }

    /* The id the n-th call of a fresh source returns. */
    [[nodiscard]] static TraceId for_index(std::uint64_t n) { return fmt::format("{:016x}", n); }

private:
    std::uint64_t count_ = 0;
};

/* Adapts a source into the copyable std::function a constructor takes: std::function needs a copyable callable, and
   a source holding a mutex is neither, so the instance sits behind a shared_ptr and one source stamps every trace
   id of the object that holds the function. */
template <class T>
    requires TraceIdSource<T>
[[nodiscard]] std::function<TraceId()> make_trace_id_fn(std::shared_ptr<T> source) {
    return [source = std::move(source)] { return (*source)(); };
}

/* The production trace-id function: one RandomTraceIdSource shared by every caller of the returned function. */
[[nodiscard]] inline std::function<TraceId()> make_random_trace_id_fn() {
    return make_trace_id_fn(std::make_shared<RandomTraceIdSource>());
}

} // namespace aw::smlq_sfw::core

#endif // CORE_TRACE_ID_HPP
