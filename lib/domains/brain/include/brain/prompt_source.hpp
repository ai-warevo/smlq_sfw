/** @file prompt_source.hpp IPromptSource — the system prompt a reply is built on, asked per generation so that a
    replacement reaches the next reply */

#ifndef BRAIN_PROMPT_SOURCE_HPP
#define BRAIN_PROMPT_SOURCE_HPP

#include <string>

namespace aw::smlq_sfw::brain {

/* `llm.system_prompt`, the persona a reply is built on while no profile is approved. `TurnPipeline` asks it on every
   generation instead of capturing the text at construction, so a value swapped into the implementation is what the
   next reply speaks in — the seam a live reload needs. It lives in brain's public contract and not in `core` because
   the app owns the reloadable holder and Brain only reads it: the seam crosses the app into this domain.

   An implementation must be safe to read while another thread replaces the value, and `current()` answers by value
   for that reason: a view into a buffer a reload is about to free would be a dangling prompt. */
class IPromptSource {
public:
    virtual ~IPromptSource() = default;

    /* The prompt as it stands now. */
    [[nodiscard]] virtual std::string current() const = 0;
};

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_PROMPT_SOURCE_HPP
