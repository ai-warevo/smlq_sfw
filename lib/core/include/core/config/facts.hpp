/** @file facts.hpp FactsConfig — the fact extraction's two switches */

#ifndef CORE_CONFIG_FACTS_HPP
#define CORE_CONFIG_FACTS_HPP

namespace aw::smlq_sfw::core {

/* What the reply's fact-extraction tail does. `enabled` false skips the extra call entirely; `extract_contacts` is
   the explicit opt-in for a contact's chat, because a contact's message is not the husband's memory. The confidence
   floor the prompt reads with is the Prompt task's setting, not this one. */
struct FactsConfig {
    bool enabled = true;
    bool extract_contacts = false;
};

} // namespace aw::smlq_sfw::core

#endif // CORE_CONFIG_FACTS_HPP
