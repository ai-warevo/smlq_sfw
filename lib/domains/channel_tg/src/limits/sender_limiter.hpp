/** @file sender_limiter.hpp The inbound per-sender buckets and the husband/contact tier selection — never logging */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_SENDER_LIMITER_HPP
#define CHANNEL_TG_SRC_SENDER_LIMITER_HPP

#include "limits/token_bucket.hpp"

#include "core/config.hpp"
#include "core/types.hpp"

#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <unordered_map>

namespace aw::smlq_sfw::channel_tg {

/* The inbound limiter behind RULE-ACCESS-02 and RULE-RATE-01: one bucket per admitted sender, the husband's tier for
   the configured id alone. Called only for senders that already passed the allowlist, so the map is bounded by the
   contact count. On the injected clock; logs nothing — the channel owns the drop's Warn. */
class SenderLimiter {
public:
    /* An empty clock means the real steady clock, as the channel's steady_clock_fn. */
    explicit SenderLimiter(const core::TelegramConfig& config,
                           std::function<std::chrono::steady_clock::time_point()> clock = {});

    /* The husband's tier only when husband_user_id is set and the sender is that id; a contact's tier for everyone
       else — for every sender while husband_user_id = 0. */
    [[nodiscard]] const core::RateLimit& tier_for(core::UserId sender_uid) const;

    /* Draws one token from the sender's bucket, full on first use; the wait when the bucket is empty, empty when a
       token was taken. */
    [[nodiscard]] std::optional<std::chrono::milliseconds> allow(core::UserId sender_uid);

    /* Drops the buckets `keep` no longer admits. A bucket exists only because the allowlist let its sender through,
       so one left behind by a contact removed from it would hold that sender's spent quota for the rest of the
       session — a re-added contact would start out throttled. The husband is kept: the roster admits him. */
    template <typename Keep>
    void retain_if(const Keep& keep) {
        std::scoped_lock lock(mutex_);
        std::erase_if(sender_buckets_, [&](const auto& entry) { return !keep(entry.first); });
    }

private:
    [[nodiscard]] std::chrono::steady_clock::time_point now() const;

    core::UserId husband_user_id_;
    core::RateLimit husband_rate_;
    core::RateLimit contact_rate_;
    std::function<std::chrono::steady_clock::time_point()> clock_;
    std::mutex mutex_;
    std::unordered_map<core::UserId, TokenBucket> sender_buckets_;
};

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_SENDER_LIMITER_HPP
