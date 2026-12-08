/** @file seen_messages.hpp The dedup cache: the last 128 (chat, message) pairs for ten minutes on the injected
    clock */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_SEEN_MESSAGES_HPP
#define CHANNEL_TG_SRC_SEEN_MESSAGES_HPP

#include "core/types.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <deque>

namespace aw::smlq_sfw::channel_tg {

/* The dedup cache behind RULE-CHAT-10: the (chat_id, message_id) pairs published in the last kSeenTtl, at most
   kMaxSeenMessages, oldest first. Written at the publish, never at the filter, so a flood the limiter drops cannot
   push the answered messages out. Time is a parameter — the channel's injected clock — and nothing here locks: the
   receive thread alone touches it. */
class SeenMessages {
public:
    static constexpr std::size_t kMaxSeenMessages = 128;
    static constexpr std::chrono::minutes kSeenTtl{10};

    /* A pure lookup — leaves no state behind that the next call would see. */
    [[nodiscard]] bool contains(core::ChatId chat_id, core::MessageId message_id,
                                std::chrono::steady_clock::time_point now) const;

    /* Insertion order is steady-clock order, so the front is both the oldest and the first to expire; past the
       bound, or once expired, the front goes. */
    void record(core::ChatId chat_id, core::MessageId message_id, std::chrono::steady_clock::time_point now);

private:
    struct Entry {
        core::ChatId chat_id;
        core::MessageId message_id;
        std::chrono::steady_clock::time_point expires_at;
    };
    std::deque<Entry> entries_;
};

inline bool SeenMessages::contains(core::ChatId chat_id, core::MessageId message_id,
                                   std::chrono::steady_clock::time_point now) const {
    return std::ranges::any_of(entries_, [&](const Entry& seen) {
        return seen.chat_id == chat_id && seen.message_id == message_id && now < seen.expires_at;
    });
}

inline void SeenMessages::record(core::ChatId chat_id, core::MessageId message_id,
                                 std::chrono::steady_clock::time_point now) {
    entries_.push_back({chat_id, message_id, now + kSeenTtl});
    while (entries_.size() > kMaxSeenMessages || now >= entries_.front().expires_at) {
        entries_.pop_front();
    }
}

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_SEEN_MESSAGES_HPP
