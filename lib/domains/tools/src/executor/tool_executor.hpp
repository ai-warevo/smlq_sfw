/** @file tool_executor.hpp ToolExecutor — the registry, the argument gate and the one bounded execution path */

#ifndef TOOLS_SRC_EXECUTOR_TOOL_EXECUTOR_HPP
#define TOOLS_SRC_EXECUTOR_TOOL_EXECUTOR_HPP

/* The implementation of `core::IToolExecutor` the domain ships: a set of providers, the catalog they make, and the
   single path every call takes. Its own factory — not the public header — is what adds the providers a build ships,
   because that is the only place allowed to know a concrete one. */

#include "core/telemetry/itelemetry.hpp"
#include "core/tools/executor.hpp"
#include "providers/tool_provider.hpp"
#include "registry/tool_registry.hpp"

#include <aw/tpl/threading/cancellation_token.hpp>
#include <aw/tpl/threading/tasks/task.hpp>

#include <cstddef>
#include <expected>
#include <memory>
#include <vector>

namespace aw::smlq_sfw::tools {

class ToolExecutor final : public core::IToolExecutor {
public:
    explicit ToolExecutor(std::shared_ptr<core::ITelemetry> telemetry);

    /* Adds one provider and registers its specs. Call it while the graph is being built, before the first call: the
       registry is immutable for the life of the run, which is what lets a lookup on the pool's threads take no lock. */
    void add_provider(std::unique_ptr<IToolProvider> provider);

    [[nodiscard]] core::ToolCatalog list_tools(core::TraceId trace_id) const override;

    /* The one path: the name decides the provider, the gate parses the arguments, the provider runs under the call's
       deadline, and the answer is capped and stamped with the call's own id. Whatever the outcome, this is the call's
       one log line — the trace, the tool and the code, never the arguments or the result. */
    [[nodiscard]] aw::tpl::threading::tasks::Task<std::expected<core::ToolResult, core::Error>>
    execute(core::ToolInvocation invocation, aw::tpl::threading::CancellationToken cancel) override;

private:
    /* Held for the per-call counter and latency a provider's arrival turns on (`tool_calls_total`, whose tool label is
       the registry's own enum, and `tool_latency_seconds`); nothing reports through it until then. */
    std::shared_ptr<core::ITelemetry> telemetry_;
    std::vector<std::unique_ptr<IToolProvider>> providers_;
    ToolRegistry registry_;
};

} // namespace aw::smlq_sfw::tools

#endif // TOOLS_SRC_EXECUTOR_TOOL_EXECUTOR_HPP
