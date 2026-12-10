/** @file tool_exposure.hpp exposed_tools — the catalog cut to the prompt's Task-instructions reserve */

#ifndef BRAIN_SRC_TOOLS_TOOL_EXPOSURE_HPP
#define BRAIN_SRC_TOOLS_TOOL_EXPOSURE_HPP

/* The tools a request may offer, chosen from the registry's catalog. A catalog that fits is exposed whole; one that
   does not is cut in catalog order, because the prompt's Task-instructions reserve — not the registry — is the bound
   on what a request carries. Task 122 replaces the cut with retrieval once the catalog is routinely over it. */

#include "core/tools/tool.hpp"
#include "core/types.hpp"

#include <cstddef>
#include <vector>

namespace aw::smlq_sfw::brain {

/* The exposure bound, paid from the 700-token Task-instructions reserve ([MEMORY.md § Prompt budget]): at most eight
   tools and 1,200 characters of the `tools` payload. A tenth tool is dropped, not truncated. */
inline constexpr std::size_t kMaxExposedTools = 8;
inline constexpr std::size_t kMaxExposedChars = 1200;

/* The catalog as a request may carry it: the leading tools that fit, in the catalog's order. The size counted is the
   wire payload's — each spec's name, description and parameter schema plus the JSON frame around them — in
   characters, the way the reply's own caps are counted. */
[[nodiscard]] std::vector<core::ToolSpec> exposed_tools(const core::ToolCatalog& catalog,
                                                        const core::TraceId& trace_id);

} // namespace aw::smlq_sfw::brain

#endif // BRAIN_SRC_TOOLS_TOOL_EXPOSURE_HPP
