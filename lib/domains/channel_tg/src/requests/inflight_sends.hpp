/** @file inflight_sends.hpp Provisional sendMessage answers holding their trace until the outcome update */

/* Private to channel_tg. The guard is hand-written: llvm-header-guard derives guards from include/ paths, which a
   header outside include/ does not have. */
#ifndef CHANNEL_TG_SRC_INFLIGHT_SENDS_HPP
#define CHANNEL_TG_SRC_INFLIGHT_SENDS_HPP

#include "core/types.hpp"

#include <algorithm>
#include <cstddef>
#include <deque>
#include <utility>

namespace aw::smlq_sfw::channel_tg {

/* The outcome of a sent message arrives as an update keyed by the provisional message sendMessage answered with; its
   trace id waits here for that update. Bounded like the request table: a message whose outcome never arrives must not
   keep its entry forever, and past the cap the oldest loses its trace id. Receive thread only — no mutex. */
class InflightSends {
public:
    static constexpr std::size_t kMaxInflightSends = 256;

    void remember(core::ChatId chat_id, core::MessageId provisional_id, core::TraceId trace_id) {
        if (sends_.size() >= kMaxInflightSends) sends_.pop_front();
        sends_.push_back(Entry{chat_id, provisional_id, std::move(trace_id)});
    }

    /* The trace id the provisional message was sent with, empty when it is not remembered. Forgets the entry. */
    [[nodiscard]] core::TraceId take_trace(core::ChatId chat_id, core::MessageId provisional_id) {
        return take_if([&](const Entry& s) { return s.chat_id == chat_id && s.provisional_id == provisional_id; });
    }

    /* The same when the outcome arrived without the message, so the chat is unknown: the provisional id alone is the
       key, and the entry is freed instead of counting as a pending send for the rest of the session. */
    [[nodiscard]] core::TraceId take_by_id(core::MessageId provisional_id) {
        return take_if([&](const Entry& s) { return s.provisional_id == provisional_id; });
    }

    [[nodiscard]] std::size_t size() const noexcept { return sends_.size(); }

private:
    template <typename Match>
    [[nodiscard]] core::TraceId take_if(Match&& match) {
        const auto it = std::ranges::find_if(sends_, std::forward<Match>(match));
        if (it == sends_.end()) return {};
        auto trace_id = std::move(it->trace_id);
        sends_.erase(it);
        return trace_id;
    }

    struct Entry {
        core::ChatId chat_id;
        core::MessageId provisional_id;
        core::TraceId trace_id;
    };
    /* Oldest first. */
    std::deque<Entry> sends_;
};

} // namespace aw::smlq_sfw::channel_tg

#endif // CHANNEL_TG_SRC_INFLIGHT_SENDS_HPP
