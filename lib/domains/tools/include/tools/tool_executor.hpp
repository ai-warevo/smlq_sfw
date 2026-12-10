/** @file tool_executor.hpp create_tool_executor — the tools domain's one production factory */

#ifndef TOOLS_TOOL_EXECUTOR_HPP
#define TOOLS_TOOL_EXECUTOR_HPP

/* What the composition root asks this domain for: one executor over the providers a build ships. The domain owns the
   registry, the argument gate, the providers and the one execution path; the root owns the object and hands it to
   Brain as `core::IToolExecutor`, so neither side links the other (docs/ARCHITECTURE.md § Domain Boundaries). */

#include "core/channel/queries.hpp"
#include "core/telemetry/itelemetry.hpp"
#include "core/tools/executor.hpp"

#include <aw/tobus/event_bus.hpp>

#include <memory>

namespace aw::smlq_sfw::tools {

/* The production set: the registry of every provider this build ships, the argument gate every call passes before a
   provider sees it, and the one execution path with its per-call deadline and its result cap.
   `queries` is the channel's read side and `bus` the one path a state-changing tool publishes its command on — both
   injected, and neither named above this factory: the domain includes `core::channel::IChannelQueries` and knows no
   TDLib type. `telemetry` is where every call is one `tool_calls_total{tool,status}` and one
   `tool_latency_seconds{tool}`; the tool label is the registry's own bounded enum, never a name the model wrote. */
[[nodiscard]] std::shared_ptr<core::IToolExecutor>
create_tool_executor(std::shared_ptr<core::ITelemetry> telemetry,
                     std::shared_ptr<core::channel::IChannelQueries> queries,
                     std::shared_ptr<aw::tobus::IEventBus> bus);

} // namespace aw::smlq_sfw::tools

#endif // TOOLS_TOOL_EXECUTOR_HPP
