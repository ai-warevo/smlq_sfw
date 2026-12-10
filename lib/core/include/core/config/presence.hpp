/** @file presence.hpp PresenceConfig — how long a chat counts as being in a conversation, and what happens to a message
    that arrives while she sleeps */

#ifndef CORE_CONFIG_PRESENCE_HPP
#define CORE_CONFIG_PRESENCE_HPP

namespace aw::smlq_sfw::core {

/* The presence phase's three settings. The window is how fresh his newest message has to be for the chat to be
   `chatting` rather than `idle`; minutes, because the reader compares durations on the injected clock and `10` is what
   an operator types — `0` is legal (a chat is never in a conversation) and a negative one is a typo the loader rejects.

   The other two are the sleep gate's: `defer_replies` is off by default, so a message that arrives while she sleeps is
   answered immediately until an operator asks for the queue, and `deferred_max_age_hours` is how long a queued message
   may wait before the tick drops it instead of resuming it — never lost to silence, but a day-old greeting answered at
   the next nightfall is not a reply either. */
struct PresenceConfig {
    int chatting_window_min = 10;
    bool defer_replies = false;
    int deferred_max_age_hours = 12;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_PRESENCE_HPP
