/** @file graph.hpp build_graph, RunState and Graph — the object graph one run owns, private to app/src/wiring/ */

#ifndef APP_SRC_WIRING_GRAPH_HPP
#define APP_SRC_WIRING_GRAPH_HPP

#include "app/runtime.hpp"
#include "brain/orchestrator.hpp"

#include <aw/tobus/subscription.hpp>

#include <atomic>
#include <expected>
#include <memory>
#include <optional>

namespace aw::smlq_sfw::app::wiring {

/* What the asynchronous callbacks report. They run on pool threads, and neither the composition root's frame nor its
   stack may be read from there once the run is under way, so the state is heap-owned and both capture a shared_ptr to
   it. stop_source itself is the host's, which must outlive the call (runtime.hpp). */
struct RunState {
    explicit RunState(StopSource& source)
        : stop_source(&source) {}

    std::atomic<int> exit_code{0};
    std::atomic<bool> start_failed{false};
    StopSource* stop_source;
};

/* The collaborators one run owns, in the order the shutdown disposes of them: the orchestrator stops before the bus
   drains, the channel stops last, and the root's channel-error subscription is cancelled after the final drain. */
struct Graph {
    std::shared_ptr<core::ITelemetry> telemetry;
    std::shared_ptr<aw::tobus::IEventBus> bus;
    std::unique_ptr<core::channel::IChannel> channel;
    std::unique_ptr<brain::Orchestrator> orchestrator;
    std::optional<aw::tobus::Subscription> channel_errors;
};

/* Builds the whole graph — telemetry, the bus, the channel, the root's channel-error reaction, the LLM client and the
   orchestrator — without starting anything. Returns the exit code on failure: kExitConfig when the metrics endpoint
   cannot be bound or libcurl cannot start, kExitFatal when the channel factory returns nothing. */
[[nodiscard]] std::expected<std::unique_ptr<Graph>, int>
build_graph(const core::Config& config, ChannelFactory channel_factory, const std::shared_ptr<RunState>& state);

} // namespace aw::smlq_sfw::app::wiring

#endif // APP_SRC_WIRING_GRAPH_HPP
