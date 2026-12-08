/** @file sender_limiter.cpp The inbound per-sender buckets and the husband/contact tier selection — never logging */

#include "limits/sender_limiter.hpp"

#include <utility>

namespace aw::smlq_sfw::channel_tg {

SenderLimiter::SenderLimiter(const core::TelegramConfig& config,
                             std::function<std::chrono::steady_clock::time_point()> clock)
    : husband_user_id_(config.husband_user_id),
      husband_rate_(config.husband_rate),
      contact_rate_(config.contact_rate),
      clock_(std::move(clock)) {}

const core::RateLimit& SenderLimiter::tier_for(core::UserId sender_uid) const {
    return husband_user_id_ != 0 && sender_uid == husband_user_id_ ? husband_rate_ : contact_rate_;
}

std::optional<std::chrono::milliseconds> SenderLimiter::allow(core::UserId sender_uid) {
    std::scoped_lock lock(mutex_);
    const auto t = now();
    auto it = sender_buckets_.find(sender_uid);
    if (it == sender_buckets_.end()) {
        it = sender_buckets_.emplace(sender_uid, TokenBucket(tier_for(sender_uid), t)).first;
    }
    return it->second.try_acquire(t);
}

std::chrono::steady_clock::time_point SenderLimiter::now() const {
    return clock_ ? clock_() : std::chrono::steady_clock::now();
}

} // namespace aw::smlq_sfw::channel_tg
