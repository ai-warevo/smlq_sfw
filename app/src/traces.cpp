/** @file traces.cpp print_traces / print_trace: the aggregated reader and a per-step breakdown on stdout, the
    storage failure on the log */

#include "app/traces.hpp"

#include "app/runtime.hpp"

#include "core/telemetry/itelemetry.hpp"
#include "storage/turn_trace_store.hpp"

#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::app {

namespace {

std::string tools_text(const std::vector<std::string>& tools) {
    if (tools.empty()) return "-";
    std::string text;
    for (const auto& tool : tools) {
        if (!text.empty()) text += ',';
        text += tool;
    }
    return text;
}

/* One database the command was pointed at but cannot open is a start-up failure, not a usage error: the operator's
   config names the path, and the path is not a secret. */
int report_open_failure(const core::Error& error) {
    tel::Error("traces: database unavailable code={}: {}", error.code_name(), error.message);
    return kExitFatal;
}

} // namespace

int print_traces(const core::Config& config, std::size_t limit) {
    if (!std::filesystem::exists(config.storage.path)) {
        tel::Error("traces: database not found path='{}' — run the bot once to create it", config.storage.path);
        return kExitFatal;
    }
    core::ITelemetry telemetry;
    auto turns = infra::storage::read_turn_traces(config.storage.path, limit, telemetry);
    if (!turns) return report_open_failure(turns.error());
    if (turns->empty()) {
        fmt::print("no turn traces in {}\n", config.storage.path);
        return kExitOk;
    }
    fmt::print("recent turns ({}):\n", turns->size());
    for (const auto& turn : *turns) {
        fmt::print("{} steps={} tokens={}/{} ms={} tools={} errors={} at={}..{}\n", turn.trace_id, turn.steps,
                   turn.tokens_in, turn.tokens_out, turn.latency_ms, tools_text(turn.tools), turn.errors, turn.first_at,
                   turn.last_at);
        auto steps = infra::storage::read_turn_trace_steps(config.storage.path, turn.trace_id, telemetry);
        if (!steps) return report_open_failure(steps.error());
        for (const auto& step : *steps) {
            fmt::print("  {:>2} {:<17} {:<8} in={} out={} ms={} tools={}\n", step.step_index,
                       core::turn_step_kind_name(step.kind), core::turn_step_status_name(step.status), step.tokens_in,
                       step.tokens_out, step.latency_ms, tools_text(step.tool_calls));
        }
    }
    return kExitOk;
}

int print_trace(const core::Config& config, const core::TraceId& trace_id) {
    if (!std::filesystem::exists(config.storage.path)) {
        tel::Error("traces: database not found path='{}' — run the bot once to create it", config.storage.path);
        return kExitFatal;
    }
    core::ITelemetry telemetry;
    auto steps = infra::storage::read_turn_trace_steps(config.storage.path, trace_id, telemetry);
    if (!steps) return report_open_failure(steps.error());
    if (steps->empty()) {
        fmt::print("no steps for trace {}\n", trace_id);
        return kExitOk;
    }
    std::int64_t tokens_in = 0;
    std::int64_t tokens_out = 0;
    std::int64_t latency_ms = 0;
    for (const auto& step : *steps) {
        tokens_in += step.tokens_in;
        tokens_out += step.tokens_out;
        latency_ms += step.latency_ms;
    }
    fmt::print("trace {} steps={} tokens={}/{} ms={}\n", trace_id, steps->size(), tokens_in, tokens_out, latency_ms);
    for (const auto& step : *steps) {
        fmt::print("  {:>2} {:<17} {:<8} in={} out={} ms={} tools={}\n", step.step_index,
                   core::turn_step_kind_name(step.kind), core::turn_step_status_name(step.status), step.tokens_in,
                   step.tokens_out, step.latency_ms, tools_text(step.tool_calls));
    }
    return kExitOk;
}

} // namespace aw::smlq_sfw::app
