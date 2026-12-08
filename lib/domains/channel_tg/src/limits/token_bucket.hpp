/** @file token_bucket.hpp Classic token bucket on an injected clock; the arithmetic every RATE bucket stands on */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_TOKEN_BUCKET_HPP
#define CHANNEL_TG_SRC_TOKEN_BUCKET_HPP

#include "core/config.hpp"

#include <chrono>
#include <optional>

namespace aw::smlq_sfw::channel_tg {

/* Classic token bucket; time is injected so tests stay deterministic. Not thread-safe by itself. */
class TokenBucket {
public:
    explicit TokenBucket(core::RateLimit limit, std::chrono::steady_clock::time_point now);

    /* Returns std::nullopt when a token was taken, otherwise the wait until one is available. */
    [[nodiscard]] std::optional<std::chrono::milliseconds> try_acquire(std::chrono::steady_clock::time_point now);

private:
    core::RateLimit limit_;
    double tokens_;
    std::chrono::steady_clock::time_point last_;
};

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_TOKEN_BUCKET_HPP
