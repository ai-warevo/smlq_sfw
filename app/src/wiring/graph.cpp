/** @file graph.cpp The object graph of one run: telemetry, the bus, the channel, the root's channel-error reaction,
    the LLM client and the orchestrator. Built, never started — the lifecycle in runtime.cpp starts and stops it. */

#include "wiring/graph.hpp"

#include "core/events/channel.hpp"
#include "llm/http_transport.hpp"
#include "llm/llama_client.hpp"
#include "platform/local_time.hpp"
#include "storage/memory_store_factory.hpp"
#include "telemetry/logger.hpp"
#include "telemetry/metrics.hpp"
#include "wiring/signals.hpp"

#include <aw/tpl/threading/tasks/async_sleep.hpp>
#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/transports/in_process_bus.hpp>

#include <chrono>
#include <exception>
#include <memory>
#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::app::wiring {

std::expected<std::unique_ptr<Graph>, int> build_graph(const core::Config& config, ChannelFactory channel_factory,
                                                       const std::shared_ptr<RunState>& state) {
    std::shared_ptr<core::ITelemetry> telemetry = std::make_shared<core::ITelemetry>();
    if (config.telemetry_enabled) {
        auto metrics = telemetry::Telemetry::create(config.metrics_bind.str());
        if (!metrics) {
            tel::Critical("app: telemetry init failed [{}]: {}", metrics.error().code_name(), metrics.error().message);
            return std::unexpected(kExitConfig);
        }
        telemetry = std::move(*metrics);
    } else {
        tel::Warn("app: telemetry_enabled=false — no /metrics or /health endpoint, container health check will fail");
    }

    aw::tobus::EventBusConfig bus_cfg;
    bus_cfg.on_error = [](std::exception_ptr ep) {
        if (ep) tel::Error("app: bus handler error: {}", describe(ep));
    };
    auto bus = std::make_shared<aw::tobus::InProcessBus>(bus_cfg);

    auto graph = std::make_unique<Graph>();
    graph->telemetry = std::move(telemetry);
    graph->bus = std::move(bus);

    /* The conversation store outlives every bus delivery that writes it: both the writer's callbacks and Brain hold
       a shared_ptr, so an in-flight save cannot outlive the connection. A database this build cannot open or
       migrate stops the start; a later write failure is logged and counted and never blocks a reply. */
    auto memory = infra::storage::create_memory_store(config.storage.path, graph->telemetry);
    if (!memory) {
        tel::Critical("app: conversation database unavailable [{}]: {}", memory.error().code_name(),
                      memory.error().message);
        return std::unexpected(kExitFatal);
    }
    graph->memory = std::move(*memory);

    auto channel = channel_factory(graph->bus, config.telegram, graph->telemetry);
    if (!channel) {
        tel::Critical("app: channel factory returned null");
        return std::unexpected(kExitFatal);
    }
    graph->channel = std::move(channel);

    /* The channel subscribes to the outbound commands itself; the composition root only owns the process-level
       reaction to a dead channel. */
    graph->channel_errors = graph->bus->subscribe<core::channel::ChannelErrorEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [state](core::channel::ChannelErrorEvent evt) -> aw::tpl::threading::tasks::Task<void> {
            tel::Critical("app: channel terminated trace_id={} error_code={}: {} — shutting down", evt.trace_id,
                          static_cast<int>(evt.code), evt.message);
            int expected = 0;
            state->exit_code.compare_exchange_strong(expected, kExitChannelTerminated);
            state->stop_source->request_stop();
            co_return;
        });

    /* The reply path: the LLM client is the one collaborator the composition root picks for Brain (it depends on
       core::llm::ILLMClient, never on libcurl). libcurl failing to start is a configuration fault, not a crash. */
    auto transport = infra::llm::make_curl_transport();
    if (!transport) {
        tel::Critical("app: libcurl could not be initialised");
        return std::unexpected(kExitConfig);
    }
    infra::llm::LlamaClientOptions llm_options;
    llm_options.endpoint = config.llm.use_mock ? config.http_mock.endpoint.str() : config.llm.endpoint.str();
    /* The one switch covers both servers: under the integration profile the double answers completions and
       embeddings alike, and `llm.endpoint`/`llm.embedding_endpoint` keep naming the real ones. */
    llm_options.embedding_endpoint =
        config.llm.use_mock ? config.http_mock.endpoint.str() : config.llm.embedding_endpoint.str();
    llm_options.model = config.llm.model;
    llm_options.embedding_model = config.llm.embedding_model;
    llm_options.embedding_dimension = config.llm.embedding_dimension;
    auto llm_client = std::make_shared<infra::llm::LlamaClient>(std::move(transport), std::move(llm_options));
    graph->orchestrator =
        brain::create_orchestrator(graph->bus, graph->telemetry, llm_client, graph->memory, config.llm.system_prompt,
                                   config.telegram.husband_user_id, config.facts);

    /* Persistence and retention are the root's: one bus consumer for both directions, and one coroutine that sleeps
       to local 03:00. Neither runs until the runtime starts the run. */
    graph->memory_writer = std::make_unique<MemoryWriter>(graph->bus, graph->memory, llm_client, graph->telemetry);
    graph->retention = std::make_unique<RetentionJob>(
        graph->memory, config.storage.retention_days, [] { return std::chrono::system_clock::now(); },
        platform::local_calendar, platform::local_time_to_unix,
        [](std::chrono::milliseconds delay, aw::tpl::threading::CancellationToken token) {
            return aw::tpl::threading::tasks::async_sleep(delay, token);
        });
    return graph;
}

} // namespace aw::smlq_sfw::app::wiring
