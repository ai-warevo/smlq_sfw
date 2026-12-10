/** @file metrics.cpp The bodies behind metrics.hpp: the Prometheus counters, gauges and histogram ITelemetry
    increments, HealthState's collectors, and the exposer that answers /metrics and /health. */

#include "telemetry/metrics.hpp"

#include "telemetry/logger.hpp"

#include <prometheus/counter.h>
#include <prometheus/exposer.h>
#include <prometheus/gauge.h>
#include <prometheus/histogram.h>
#include <prometheus/metric_family.h>
#include <prometheus/registry.h>
#include <prometheus/text_serializer.h>

#include <array>
#include <exception>
#include <fmt/core.h>
#include <string>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::telemetry {

namespace {

/* Prometheus gauges for HealthState; registered on /health and /metrics. */
class HealthCollectable final : public prometheus::Collectable {
public:
    explicit HealthCollectable(const HealthState& state)
        : state_(state) {}

    [[nodiscard]] std::vector<prometheus::MetricFamily> Collect() const override {
        std::vector<prometheus::MetricFamily> families;
        const auto gauge = [&](const char* name, const char* help, double value) {
            prometheus::MetricFamily family;
            family.name = name;
            family.help = help;
            family.type = prometheus::MetricType::Gauge;
            family.metric.emplace_back();
            family.metric.back().gauge.value = value;
            families.push_back(std::move(family));
        };
        gauge("tg_health_authorized", "1 when the Telegram session is authorized, else 0",
              state_.authorized() ? 1.0 : 0.0);
        gauge("tg_health_connected", "1 when the transport can reach Telegram, else 0 (authorized alone is not enough)",
              state_.connected() ? 1.0 : 0.0);
        gauge("tg_health_uptime_seconds", "Seconds since process start", state_.uptime_seconds());
        gauge("tg_health_last_received_timestamp_seconds", "Unix time of the last accepted message, 0 = never",
              static_cast<double>(state_.last_received()));
        gauge("tg_health_last_sent_timestamp_seconds", "Unix time of the last delivered message, 0 = never",
              static_cast<double>(state_.last_sent()));
        gauge("llm_health_last_ok_timestamp_seconds",
              "Unix time of the last successful completion, 0 = never; informational, not part of the container health "
              "check",
              static_cast<double>(state_.last_llm_ok()));
        return families;
    }

private:
    const HealthState& state_;
};

constexpr std::array<core::ReceiveStatus, 2> kReceiveStatuses{core::ReceiveStatus::accepted,
                                                              core::ReceiveStatus::filtered};
constexpr std::array<core::SendStatus, 3> kSendStatuses{core::SendStatus::ok, core::SendStatus::error,
                                                        core::SendStatus::dropped};
constexpr std::array<core::LlmStatus, 5> kLlmStatuses{core::LlmStatus::ok, core::LlmStatus::unavailable,
                                                      core::LlmStatus::timeout, core::LlmStatus::rate_limited,
                                                      core::LlmStatus::invalid_response};
constexpr std::array<core::BrainDropReason, 2> kBrainDropReasons{core::BrainDropReason::lane_full,
                                                                 core::BrainDropReason::inflight};
constexpr std::array<core::MemoryStatus, 2> kMemoryStatuses{core::MemoryStatus::ok, core::MemoryStatus::error};
constexpr std::array<core::SqliteErrorKind, 3> kSqliteErrorKinds{
    core::SqliteErrorKind::busy, core::SqliteErrorKind::schema, core::SqliteErrorKind::query};
constexpr std::array<core::EmbeddingStatus, 3> kEmbeddingStatuses{
    core::EmbeddingStatus::ok, core::EmbeddingStatus::error, core::EmbeddingStatus::dimension_mismatch};
constexpr std::array<core::HistoryImportStatus, 3> kHistoryImportStatuses{
    core::HistoryImportStatus::imported, core::HistoryImportStatus::skipped, core::HistoryImportStatus::quarantined};
constexpr std::array<core::ReloadResult, 4> kReloadResults{core::ReloadResult::applied,
                                                           core::ReloadResult::restart_only,
                                                           core::ReloadResult::unchanged, core::ReloadResult::invalid};
/* The processing path is the presence pause plus the generation, and a generation may run to its 45-second
   deadline: the histogram has to resolve that range, or every slow reply lands in +Inf. */
constexpr std::array<double, 16> kProcessingBuckets{0.001, 0.005, 0.01, 0.025, 0.05, 0.1,  0.25, 0.5,
                                                    1.0,   2.5,   5.0,  10.0,  20.0, 30.0, 45.0, 60.0};
/* Up to the generation deadline, so the top bucket is the timeout itself. */
constexpr std::array<double, 13> kGenerationBuckets{0.05, 0.1, 0.25, 0.5,  1.0,  2.0, 3.0,
                                                    5.0,  8.0, 12.0, 20.0, 30.0, 45.0};
/* A local SQLite search over 32 rows is sub-millisecond; the top bucket still resolves a stalled disk. */
constexpr std::array<double, 13> kSearchBuckets{0.0001, 0.00025, 0.0005, 0.001, 0.0025, 0.005, 0.01,
                                                0.025,  0.05,    0.1,    0.25,  0.5,    1.0};
/* The candidate window is 32 and the answer is at most 8, so 8 is the top bucket. */
constexpr std::array<double, 5> kSearchHitBuckets{0.0, 1.0, 2.0, 4.0, 8.0};

const char* label(core::ReceiveStatus status) {
    return status == core::ReceiveStatus::accepted ? "accepted" : "filtered";
}

const char* label(core::SendStatus status) {
    switch (status) {
    case core::SendStatus::ok:
        return "ok";
    case core::SendStatus::error:
        return "error";
    case core::SendStatus::dropped:
        return "dropped";
    }
    return "error";
}

const char* label(core::LlmStatus status) {
    switch (status) {
    case core::LlmStatus::ok:
        return "ok";
    case core::LlmStatus::unavailable:
        return "unavailable";
    case core::LlmStatus::timeout:
        return "timeout";
    case core::LlmStatus::rate_limited:
        return "rate_limited";
    case core::LlmStatus::invalid_response:
        return "invalid_response";
    }
    return "unavailable";
}

const char* label(core::BrainDropReason reason) {
    return reason == core::BrainDropReason::lane_full ? "lane_full" : "inflight";
}

const char* label(core::MemoryStatus status) {
    return status == core::MemoryStatus::ok ? "ok" : "error";
}

const char* label(core::SqliteErrorKind kind) {
    switch (kind) {
    case core::SqliteErrorKind::busy:
        return "busy";
    case core::SqliteErrorKind::schema:
        return "schema";
    case core::SqliteErrorKind::query:
        return "query";
    }
    return "query";
}

const char* label(core::EmbeddingStatus status) {
    switch (status) {
    case core::EmbeddingStatus::ok:
        return "ok";
    case core::EmbeddingStatus::error:
        return "error";
    case core::EmbeddingStatus::dimension_mismatch:
        return "dimension_mismatch";
    }
    return "error";
}

const char* label(core::HistoryImportStatus status) {
    switch (status) {
    case core::HistoryImportStatus::imported:
        return "imported";
    case core::HistoryImportStatus::skipped:
        return "skipped";
    case core::HistoryImportStatus::quarantined:
        return "quarantined";
    }
    return "skipped";
}

const char* label(core::ReloadResult result) {
    switch (result) {
    case core::ReloadResult::applied:
        return "applied";
    case core::ReloadResult::restart_only:
        return "restart_only";
    case core::ReloadResult::unchanged:
        return "unchanged";
    case core::ReloadResult::invalid:
        return "invalid";
    }
    return "invalid";
}

} // namespace

struct Telemetry::Impl {
    HealthState health;
    std::shared_ptr<prometheus::Registry> registry = std::make_shared<prometheus::Registry>();
    std::shared_ptr<HealthCollectable> health_collectable = std::make_shared<HealthCollectable>(health);
    std::array<prometheus::Counter*, kReceiveStatuses.size()> received{};
    std::array<prometheus::Counter*, kSendStatuses.size()> sent{};
    prometheus::Histogram* processing = nullptr;
    std::array<prometheus::Counter*, kLlmStatuses.size()> llm{};
    prometheus::Histogram* llm_generation = nullptr;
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
    /* Declared last: the HTTP server stops first, before anything it reads is destroyed. */
    std::unique_ptr<prometheus::Exposer> exposer;
};

std::expected<std::unique_ptr<Telemetry>, core::Error> Telemetry::create(std::string_view bind) {
    auto impl = std::make_unique<Impl>();

    auto& received = prometheus::BuildCounter()
                         .Name("tg_messages_received_total")
                         .Help("Incoming messages by outcome")
                         .Register(*impl->registry);
    for (const auto status : kReceiveStatuses) {
        impl->received.at(static_cast<std::size_t>(status)) = &received.Add({{"status", label(status)}});
    }
    auto& sent = prometheus::BuildCounter()
                     .Name("tg_messages_sent_total")
                     .Help("Outgoing messages by outcome")
                     .Register(*impl->registry);
    for (const auto status : kSendStatuses) {
        impl->sent.at(static_cast<std::size_t>(status)) = &sent.Add({{"status", label(status)}});
    }
    impl->processing = &prometheus::BuildHistogram()
                            .Name("tg_message_processing_seconds")
                            .Help("Brain handling time: message received to reply published")
                            .Register(*impl->registry)
                            .Add({}, std::vector<double>(kProcessingBuckets.begin(), kProcessingBuckets.end()));
    auto& llm = prometheus::BuildCounter()
                    .Name("llm_requests_total")
                    .Help("Completions by outcome; the client's retries are one request")
                    .Register(*impl->registry);
    for (const auto status : kLlmStatuses) {
        impl->llm.at(static_cast<std::size_t>(status)) = &llm.Add({{"status", label(status)}});
    }
    impl->llm_generation = &prometheus::BuildHistogram()
                                .Name("llm_generation_latency_seconds")
                                .Help("Time of one completion, the client's retries included")
                                .Register(*impl->registry)
                                .Add({}, std::vector<double>(kGenerationBuckets.begin(), kGenerationBuckets.end()));
    impl->waiting_chats = &prometheus::BuildGauge()
                               .Name("brain_waiting_chats")
                               .Help("Chats waiting for Brain's one attention lane")
                               .Register(*impl->registry)
                               .Add({});
    auto& brain_dropped = prometheus::BuildCounter()
                              .Name("brain_messages_dropped_total")
                              .Help("Messages the brain runner dropped, by the bound that refused them")
                              .Register(*impl->registry);
    for (const auto reason : kBrainDropReasons) {
        impl->brain_dropped.at(static_cast<std::size_t>(reason)) = &brain_dropped.Add({{"reason", label(reason)}});
    }
    const auto memory_counter = [&](const char* name, const char* help) {
        auto& family = prometheus::BuildCounter().Name(name).Help(help).Register(*impl->registry);
        std::array<prometheus::Counter*, kMemoryStatuses.size()> counters{};
        for (const auto status : kMemoryStatuses) {
            counters.at(static_cast<std::size_t>(status)) = &family.Add({{"status", label(status)}});
        }
        return counters;
    };
    impl->memory_saved = memory_counter("memory_save_total", "Conversation-store writes by outcome");
    impl->memory_read = memory_counter("memory_read_total", "Conversation-store reads by outcome");
    impl->memory_deleted = memory_counter("memory_delete_total", "Conversation-store retention deletes by outcome");
    auto& sqlite_errors = prometheus::BuildCounter()
                              .Name("sqlite_errors_total")
                              .Help("SQLite refusals, by what they were: busy, schema or query")
                              .Register(*impl->registry);
    for (const auto kind : kSqliteErrorKinds) {
        impl->sqlite_errors.at(static_cast<std::size_t>(kind)) = &sqlite_errors.Add({{"kind", label(kind)}});
    }
    auto& embeddings = prometheus::BuildCounter()
                           .Name("embedding_requests_total")
                           .Help("Embedding calls by outcome: ok, error or a configured-dimension mismatch")
                           .Register(*impl->registry);
    for (const auto status : kEmbeddingStatuses) {
        impl->embeddings.at(static_cast<std::size_t>(status)) = &embeddings.Add({{"status", label(status)}});
    }
    impl->memory_search = &prometheus::BuildHistogram()
                               .Name("memory_search_latency_seconds")
                               .Help("Time of one semantic search over the bounded candidate window")
                               .Register(*impl->registry)
                               .Add({}, std::vector<double>(kSearchBuckets.begin(), kSearchBuckets.end()));
    impl->memory_search_hits = &prometheus::BuildHistogram()
                                    .Name("memory_search_hits")
                                    .Help("Hits one successful semantic search returned; a failed search reports none")
                                    .Register(*impl->registry)
                                    .Add({}, std::vector<double>(kSearchHitBuckets.begin(), kSearchHitBuckets.end()));

    impl->facts_written = &prometheus::BuildCounter()
                               .Name("facts_written_total")
                               .Help("Facts the extraction stored, one increment per written fact")
                               .Register(*impl->registry)
                               .Add({});
    impl->facts_rejected = &prometheus::BuildCounter()
                                .Name("facts_rejected_total")
                                .Help("Extractions that stored nothing: a failed call or an answer the schema refused")
                                .Register(*impl->registry)
                                .Add({});
    impl->facts_used = &prometheus::BuildCounter()
                            .Name("facts_used_total")
                            .Help("Facts a reply prompt carried, one increment per fact in its section")
                            .Register(*impl->registry)
                            .Add({});
    auto& import_records = prometheus::BuildCounter()
                               .Name("history_import_records_total")
                               .Help("History-import records by outcome: imported, skipped or quarantined")
                               .Register(*impl->registry);
    for (const auto status : kHistoryImportStatuses) {
        impl->import_records.at(static_cast<std::size_t>(status)) = &import_records.Add({{"status", label(status)}});
    }
    impl->import_batches = &prometheus::BuildCounter()
                                .Name("history_import_batches_total")
                                .Help("History-import batches committed, one transaction and its cursor each")
                                .Register(*impl->registry)
                                .Add({});
    /* The label is the approved profile's version, 0 being the fallback persona: a small integer, not an id, and a
       series appears only for a version a reply was actually built on. */
    impl->personality_loads = &prometheus::BuildCounter()
                                   .Name("personality_profile_load_total")
                                   .Help("Reply prompts by the personality profile version they were built on; "
                                         "0 is the fallback llm.system_prompt")
                                   .Register(*impl->registry);
    impl->personality_redactions = &prometheus::BuildCounter()
                                        .Name("personality_redaction_total")
                                        .Help("Items the personality redactor removed before they reached the prompt")
                                        .Register(*impl->registry)
                                        .Add({});
    /* The editor's reload: one increment per attempt, labelled by what it applied, so a file that keeps failing
       validation is visible on a dashboard rather than only in the log. */
    auto& reloads = prometheus::BuildCounter()
                        .Name("config_reload_total")
                        .Help("Configuration reload attempts by outcome: applied, restart_only, unchanged or invalid")
                        .Register(*impl->registry);
    for (const auto result : kReloadResults) {
        impl->reloads.at(static_cast<std::size_t>(result)) = &reloads.Add({{"result", label(result)}});
    }

    try {
        /* The exposer's defaults are two worker threads and no request deadline, and /health shares this server: two
           slow or half-open scrapes would occupy both threads and leave the container health check unanswered.
           Four threads and a 5 s deadline bound that. They are civetweb options, so the exposer is built from the
           option list rather than the (bind, threads) constructor. */
        impl->exposer = std::make_unique<prometheus::Exposer>(std::vector<std::string>{
            "listening_ports", std::string(bind), "num_threads", "4", "request_timeout_ms", "5000"});
    } catch (const std::exception& e) {
        core::Error err(core::ErrorCode::config_invalid, fmt::format("metrics_bind '{}' unusable: {}", bind, e.what()));
        Critical("telemetry: {}", err.message);
        return std::unexpected(std::move(err));
    }
    impl->exposer->RegisterCollectable(impl->registry, "/metrics");
    impl->exposer->RegisterCollectable(impl->health_collectable, "/metrics");
    impl->exposer->RegisterCollectable(impl->health_collectable, "/health");
    Info("telemetry: serving /metrics and /health on {}", bind);
    return std::unique_ptr<Telemetry>(new Telemetry(std::move(impl)));
}

Telemetry::Telemetry(std::unique_ptr<Impl> impl)
    : impl_(std::move(impl)) {}
Telemetry::~Telemetry() = default;

void Telemetry::set_authorized(bool authorized) {
    impl_->health.set_authorized(authorized);
}

void Telemetry::set_connection_state(core::ConnectionState state) {
    impl_->health.set_connected(state == core::ConnectionState::ready);
}

void Telemetry::message_received(core::ReceiveStatus status) {
    impl_->received.at(static_cast<std::size_t>(status))->Increment();
    if (status == core::ReceiveStatus::accepted) impl_->health.stamp_received();
}

void Telemetry::message_sent(core::SendStatus status) {
    impl_->sent.at(static_cast<std::size_t>(status))->Increment();
    if (status == core::SendStatus::ok) impl_->health.stamp_sent();
}

void Telemetry::observe_processing(std::chrono::duration<double> elapsed) {
    impl_->processing->Observe(elapsed.count());
}

void Telemetry::llm_request(core::LlmStatus status) {
    impl_->llm.at(static_cast<std::size_t>(status))->Increment();
    if (status == core::LlmStatus::ok) impl_->health.stamp_llm_ok();
}

void Telemetry::observe_llm_generation(std::chrono::duration<double> elapsed) {
    impl_->llm_generation->Observe(elapsed.count());
}

void Telemetry::set_waiting_chats(std::size_t chats) {
    impl_->waiting_chats->Set(static_cast<double>(chats));
}

void Telemetry::brain_message_dropped(core::BrainDropReason reason) {
    impl_->brain_dropped.at(static_cast<std::size_t>(reason))->Increment();
}

void Telemetry::memory_save(core::MemoryStatus status) {
    impl_->memory_saved.at(static_cast<std::size_t>(status))->Increment();
}

void Telemetry::memory_read(core::MemoryStatus status) {
    impl_->memory_read.at(static_cast<std::size_t>(status))->Increment();
}

void Telemetry::memory_delete(core::MemoryStatus status) {
    impl_->memory_deleted.at(static_cast<std::size_t>(status))->Increment();
}

void Telemetry::sqlite_error(core::SqliteErrorKind kind) {
    impl_->sqlite_errors.at(static_cast<std::size_t>(kind))->Increment();
}

void Telemetry::embedding_request(core::EmbeddingStatus status) {
    impl_->embeddings.at(static_cast<std::size_t>(status))->Increment();
}

void Telemetry::observe_memory_search(std::chrono::duration<double> elapsed) {
    impl_->memory_search->Observe(elapsed.count());
}

void Telemetry::memory_search_hits(std::size_t hits) {
    impl_->memory_search_hits->Observe(static_cast<double>(hits));
}

void Telemetry::facts_written() {
    impl_->facts_written->Increment();
}

void Telemetry::facts_rejected() {
    impl_->facts_rejected->Increment();
}

void Telemetry::facts_used(std::size_t facts) {
    impl_->facts_used->Increment(static_cast<double>(facts));
}

void Telemetry::history_import_record(core::HistoryImportStatus status) {
    impl_->import_records.at(static_cast<std::size_t>(status))->Increment();
}

void Telemetry::history_import_batch() {
    impl_->import_batches->Increment();
}

void Telemetry::personality_profile_load(std::int64_t version) {
    impl_->personality_loads->Add({{"version", std::to_string(version)}}).Increment();
}

void Telemetry::personality_redaction(std::size_t removed) {
    impl_->personality_redactions->Increment(static_cast<double>(removed));
}

void Telemetry::config_reload(core::ReloadResult result) {
    impl_->reloads.at(static_cast<std::size_t>(result))->Increment();
}

std::string Telemetry::render() const {
    auto families = impl_->registry->Collect();
    for (auto& family : impl_->health_collectable->Collect())
        families.push_back(std::move(family));
    return prometheus::TextSerializer().Serialize(families);
}

const HealthState& Telemetry::health() const noexcept {
    return impl_->health;
}

} // namespace aw::smlq_sfw::telemetry
