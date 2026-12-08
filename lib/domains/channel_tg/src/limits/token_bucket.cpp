/** @file token_bucket.cpp Classic token bucket on an injected clock; the arithmetic every RATE bucket stands on */

#include "limits/token_bucket.hpp"

#include <algorithm>
#include <cstdint>

namespace aw::smlq_sfw::channel_tg {

TokenBucket::TokenBucket(core::RateLimit limit, std::chrono::steady_clock::time_point now)
    : limit_(limit),
      tokens_(limit.burst),
      last_(now) {}

std::optional<std::chrono::milliseconds> TokenBucket::try_acquire(std::chrono::steady_clock::time_point now) {
    const double elapsed = std::chrono::duration<double>(now - last_).count();
    if (elapsed > 0) {
        tokens_ = std::min(limit_.burst, tokens_ + (elapsed * limit_.refill_per_sec));
        last_ = now;
    }
    if (tokens_ >= 1.0) {
        tokens_ -= 1.0;
        return std::nullopt;
    }
    if (limit_.refill_per_sec <= 0) return std::chrono::milliseconds::max();
    return std::chrono::milliseconds(static_cast<std::int64_t>((1.0 - tokens_) / limit_.refill_per_sec * 1000.0) + 1);
}

} // namespace aw::smlq_sfw::channel_tg
