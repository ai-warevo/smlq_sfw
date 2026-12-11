/** @file graph_rig.cpp E2eGraph: the production assembly with the scripted model and the injected clocks */

#include "graph_rig.hpp"

#include "storage/deferred_turn_store.hpp"

#include <stdexcept>
#include <utility>

namespace e2e {

namespace storage = aw::smlq_sfw::infra::storage;

E2eGraph::E2eGraph(ChannelOptions options)
    : channel_(std::move(options)),
      model_(std::make_shared<E2eModel>()),
      prompt_(std::make_shared<brain::testing::TestPromptSource>("you are a companion")) {
    auto deferred = storage::create_deferred_turn_store(channel_.db_path(), channel_.telemetry());
    if (!deferred) throw std::runtime_error("e2e: deferred store failed: " + deferred.error().message);
    deferred_ = std::move(*deferred);

    brain::OrchestratorDeps deps;
    deps.echo_delay = std::make_shared<brain::testing::FixedDelay>(std::chrono::milliseconds{0});
    deps.sleep = sleep_;
    deps.steady_clock = [fake = steady_] { return fake.t; };
    deps.wall_clock = wall_;
    deps.calendar = brain::testing::utc_calendar;
    deps.to_unix = brain::testing::utc_to_unix;
    deps.next_quiet_end = [](std::chrono::system_clock::time_point) -> std::optional<core::Timestamp> {
        return std::nullopt;
    };

    core::FactsConfig facts;
    facts.enabled = false;
    core::BrainConfig reply;
    reply.typos_enabled = false;
    auto built = brain::create_orchestrator(channel_.bus(), channel_.telemetry(), model_, channel_.store(), deferred_,
                                            /*tools=*/nullptr, prompt_, kHusband, facts, reply, core::ProactiveConfig{},
                                            core::QuietHoursConfig{}, core::PresenceConfig{}, core::LlmToolsConfig{},
                                            channel_.queries(), /*transcriber=*/{}, /*describer=*/{}, deps);
    orchestrator_ = std::move(built.orchestrator);
    proactive_ = std::move(built.proactive);
    intake_ = std::make_unique<aw::smlq_sfw::app::wiring::TurnIntake>(channel_.bus());
    orchestrator_->start();
}

E2eGraph::~E2eGraph() {
    if (intake_) intake_->stop();
    if (orchestrator_) orchestrator_->stop();
}

} // namespace e2e
