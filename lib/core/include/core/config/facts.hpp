/** @file facts.hpp FactsConfig — the fact extraction's two switches and the prompt's confidence floor */

#ifndef CORE_CONFIG_FACTS_HPP
#define CORE_CONFIG_FACTS_HPP

namespace aw::smlq_sfw::core {

/* What the reply's fact-extraction tail does, and what the prompt's facts section reads with. `enabled` false skips
   the extra call entirely; `extract_contacts` is the explicit opt-in for a contact's chat, because a contact's message
   is not the husband's memory; `min_confidence` is the floor a stored fact must reach to reach the reply — a lower one
   stays stored and unused. */
struct FactsConfig {
    bool enabled = true;
    bool extract_contacts = false;
    double min_confidence = 0.6;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_FACTS_HPP
