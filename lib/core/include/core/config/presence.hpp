/** @file presence.hpp PresenceConfig — how long a chat counts as being in a conversation */

#ifndef CORE_CONFIG_PRESENCE_HPP
#define CORE_CONFIG_PRESENCE_HPP

namespace aw::smlq_sfw::core {

/* The one window the presence phase reads: how fresh his newest message has to be for the chat to be `chatting` rather
   than `idle`. Minutes, because the reader compares durations on the injected clock and `10` is what an operator types;
   `0` is legal — a chat is never in a conversation — and a negative one is a typo the loader rejects. */
struct PresenceConfig {
    int chatting_window_min = 10;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_PRESENCE_HPP
