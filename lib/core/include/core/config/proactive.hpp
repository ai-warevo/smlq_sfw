/** @file proactive.hpp ProactiveConfig — whether she may write first, on which budget, and the owner's overrides */

#ifndef CORE_CONFIG_PROACTIVE_HPP
#define CORE_CONFIG_PROACTIVE_HPP

namespace aw::smlq_sfw::core {

/* The bounds of writing first, one object for every producer. `enabled` is the owner's opt-in and the default is off:
   a companion that writes first before anybody asked for one is spam. `cooldown_hours` is the time between two
   proactive messages in one chat and `daily_budget` how many that chat gets in one local calendar day; 0 is a legal
   value for both — no cooldown, and never — and a negative one is a typo the loader rejects. `ignore_quiet_hours` is
   the owner's explicit override of the shared night, and nothing else bypasses it. */
struct ProactiveConfig {
    bool enabled = false;
    int cooldown_hours = 6;
    int daily_budget = 2;
    bool ignore_quiet_hours = false;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_PROACTIVE_HPP
