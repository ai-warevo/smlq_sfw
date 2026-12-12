/** @file brain.hpp BrainConfig — the reply's own switches, none of them part of the model's contract */

#ifndef CORE_CONFIG_BRAIN_HPP
#define CORE_CONFIG_BRAIN_HPP

namespace aw::smlq_sfw::core {

/* How the reply is written and sent once the model has answered. `typos_enabled` turns the character's small
   deliberate imperfections off in one flag: the 2 % adjacent swap and the 2 % neighbour substitution are output
   texture, so a reply is readable either way — the flag only decides whether it looks typed.
   `live_reply` is whether a reply is read as it is written and sent as consecutive messages — a typing indicator and
   a pause before each after the first — instead of one text once it is whole. Off sends every reply once, as a turn
   with a tool to call and a turn with nothing to answer always do. */
struct BrainConfig {
    bool typos_enabled = true;
    bool live_reply = true;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_BRAIN_HPP
