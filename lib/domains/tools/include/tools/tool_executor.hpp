/** @file tool_executor.hpp create_tool_executor — the tools domain's one production factory */

#ifndef TOOLS_TOOL_EXECUTOR_HPP
#define TOOLS_TOOL_EXECUTOR_HPP

/* What the composition root asks this domain for: one executor over the providers a build ships. The domain owns the
   registry, the argument gate, the providers and the one execution path; the root owns the object and hands it to
   Brain as `core::IToolExecutor`, so neither side links the other (docs/ARCHITECTURE.md § Domain Boundaries). */

#include "core/telemetry/itelemetry.hpp"
#include "core/tools/executor.hpp"

#include <memory>

namespace aw::smlq_sfw::tools {

/* The production set: the registry of every provider this build ships, the argument gate every call passes before a
   provider sees it, and the one execution path with its per-call deadline and its result cap. The build ships no
   provider yet, so the catalog is version 0 and every call is `tool_unknown`; this is the shape the first provider
   plugs into.
   `telemetry` is where the call counter and latency report once a provider exists — the tool label is the registry's
   own bounded enum, never a name the model wrote. */
[[nodiscard]] std::shared_ptr<core::IToolExecutor> create_tool_executor(std::shared_ptr<core::ITelemetry> telemetry);

} // namespace aw::smlq_sfw::tools

#endif // TOOLS_TOOL_EXECUTOR_HPP
