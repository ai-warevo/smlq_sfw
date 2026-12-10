/** @file metrics_impl.hpp Telemetry::Impl and the health collector behind it — the state the registry is built into */

/* A private src/ header, not an include/: the family table and the state it lives in are one responsibility, apart
   from the exposer that serves them and from the calls a domain makes (metrics_report.cpp). Split from metrics.cpp
   when that file crossed the 500-line ceiling. */

#ifndef TELEMETRY_SRC_METRICS_IMPL_HPP
#define TELEMETRY_SRC_METRICS_IMPL_HPP

#include "telemetry/metrics.hpp"

#include "metrics_labels.hpp"

#include <prometheus/collectable.h>
#include <prometheus/counter.h>
#include <prometheus/exposer.h>
#include <prometheus/gauge.h>
#include <prometheus/histogram.h>
#include <prometheus/metric_family.h>
#include <prometheus/registry.h>

#include <array>
#include <memory>
#include <vector>

namespace aw::smlq_sfw::telemetry {

/* Prometheus gauges for HealthState; registered on /health and /metrics. Defined by metrics.cpp with the exposer that
   registers it. */
class HealthCollectable final : public prometheus::Collectable {
public:
    explicit HealthCollectable(const HealthState& state)
        : state_(state) {}

    [[nodiscard]] std::vector<prometheus::MetricFamily> Collect() const override;

private:
    const HealthState& state_;
};

struct Telemetry::Impl {
    HealthState health;
    std::shared_ptr<prometheus::Registry> registry = std::make_shared<prometheus::Registry>();
    std::shared_ptr<HealthCollectable> health_collectable = std::make_shared<HealthCollectable>(health);
    std::array<prometheus::Counter*, kReceiveStatuses.size()> received{};
    /* Two dimensions: the kind of media a message carried and what the filter did with it. */
    std::array<std::array<prometheus::Counter*, kMediaStatuses.size()>, kMediaKinds.size()> media_received{};
    /* The hearing path: one outcome per request, and the latency of the call a cache hit skips. */
    std::array<prometheus::Counter*, kTranscriptionStatuses.size()> transcriptions{};
    prometheus::Histogram* transcription_latency = nullptr;
    std::array<prometheus::Counter*, kSendStatuses.size()> sent{};
    prometheus::Histogram* processing = nullptr;
    std::array<prometheus::Counter*, kLlmStatuses.size()> llm{};
    prometheus::Histogram* llm_generation = nullptr;
    prometheus::Histogram* llm_tool_rounds = nullptr;
    prometheus::Gauge* waiting_chats = nullptr;
    std::array<prometheus::Counter*, kBrainDropReasons.size()> brain_dropped{};
    std::array<prometheus::Counter*, kMemoryStatuses.size()> memory_saved{};
    std::array<prometheus::Counter*, kMemoryStatuses.size()> memory_read{};
    std::array<prometheus::Counter*, kMemoryStatuses.size()> memory_deleted{};
    std::array<prometheus::Counter*, kSqliteErrorKinds.size()> sqlite_errors{};
    std::array<prometheus::Counter*, kEmbeddingStatuses.size()> embeddings{};
    prometheus::Histogram* memory_search = nullptr;
    prometheus::Histogram* memory_search_hits = nullptr;
    prometheus::Counter* facts_written = nullptr;
    prometheus::Counter* facts_rejected = nullptr;
    prometheus::Counter* facts_used = nullptr;
    std::array<prometheus::Counter*, kHistoryImportStatuses.size()> import_records{};
    prometheus::Counter* import_batches = nullptr;
    /* A family, not an array: the label is an approved version number, so the series follow the approvals. */
    prometheus::Family<prometheus::Counter>* personality_loads = nullptr;
    prometheus::Counter* personality_redactions = nullptr;
    std::array<prometheus::Counter*, kReloadResults.size()> reloads{};
    std::array<prometheus::Counter*, kMoodLabels.size()> mood_updates{};
    prometheus::Counter* mood_loads = nullptr;
    prometheus::Counter* proactive_attempts = nullptr;
    prometheus::Counter* proactive_sent = nullptr;
    std::array<prometheus::Counter*, kProactiveSuppressions.size()> proactive_suppressed{};
    std::array<prometheus::Counter*, kActivityStates.size()> activity_states{};
    std::array<prometheus::Counter*, kDeferredStatuses.size()> deferred{};
    prometheus::Gauge* deferred_pending = nullptr;
    /* Two dimensions: the tool's bounded label and the call's outcome. */
    std::array<std::array<prometheus::Counter*, kToolStatuses.size()>, kToolNames.size()> tool_calls{};
    std::array<prometheus::Histogram*, kToolNames.size()> tool_latency{};
    /* Declared last: the HTTP server stops first, before anything it reads is destroyed. */
    std::unique_ptr<prometheus::Exposer> exposer;
};

} // namespace aw::smlq_sfw::telemetry

#endif // TELEMETRY_SRC_METRICS_IMPL_HPP
