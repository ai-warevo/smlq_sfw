/** @file metrics.cpp The bodies behind metrics.hpp: the Prometheus counters, gauges and histogram ITelemetry
    increments, HealthState's collectors, and the exposer that answers /metrics and /health. */

#include "telemetry/metrics.hpp"

#include "telemetry/logger.hpp"

#include "metrics_labels.hpp"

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
    impl->llm_tool_rounds = &prometheus::BuildHistogram()
                                 .Name("llm_tool_rounds")
                                 .Help("Generations one message's tool loop made: 1 is a plain reply")
                                 .Register(*impl->registry)
                                 .Add({}, std::vector<double>(kToolRoundBuckets.begin(), kToolRoundBuckets.end()));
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
    /* Mood's two: the transition by the label it left (the three components stay off the metric set; `error` is a
       proposal that never reached the engine), and how often a chat's state was read. */
    auto& mood_updates = prometheus::BuildCounter()
                             .Name("mood_updates_total")
                             .Help("Mood updates applied, by the label they left: sad, neutral or happy, and error "
                                   "for a proposal that was refused")
                             .Register(*impl->registry);
    for (const auto mood : kMoodLabels) {
        impl->mood_updates.at(static_cast<std::size_t>(mood)) = &mood_updates.Add({{"label", label(mood)}});
    }
    impl->mood_loads = &prometheus::BuildCounter()
                            .Name("mood_state_load_total")
                            .Help("Reads of a chat's mood state, the load inside an update included")
                            .Register(*impl->registry)
                            .Add({});
    /* Initiative's three: every tenth of a minute the engine asks the policy, a suppressed occurrence is counted by
       the bound or gate that stopped it, and a sent one is the message that went out — attempts minus sent minus
       suppressed is what a bound refused or a shutdown cancelled. */
    impl->proactive_attempts = &prometheus::BuildCounter()
                                    .Name("proactive_attempts_total")
                                    .Help("Proactive ticks that asked the policy, whatever the answer")
                                    .Register(*impl->registry)
                                    .Add({});
    impl->proactive_sent = &prometheus::BuildCounter()
                                .Name("proactive_sent_total")
                                .Help("Proactive messages a turn published")
                                .Register(*impl->registry)
                                .Add({});
    auto& proactive_suppressed =
        prometheus::BuildCounter()
            .Name("proactive_suppressed_total")
            .Help("Proactive messages not written, by the first bound or gate that stopped them: disabled, "
                  "quiet_hours, cooldown, daily_budget, activity, duplicate or resource")
            .Register(*impl->registry);
    for (const auto reason : kProactiveSuppressions) {
        impl->proactive_suppressed.at(static_cast<std::size_t>(reason)) =
            &proactive_suppressed.Add({{"reason", label(reason)}});
    }
    /* Presence: one series per state the engine answered, so a run says how much of it was night, how much was an
       idle chat and how much a conversation. */
    auto& activity_states = prometheus::BuildCounter()
                                .Name("activity_state_total")
                                .Help("Answers of the activity engine, by the state it answered: sleeping, idle or "
                                      "chatting")
                                .Register(*impl->registry);
    for (const auto state : kActivityStates) {
        impl->activity_states.at(static_cast<std::size_t>(state)) = &activity_states.Add({{"state", label(state)}});
    }
    /* The queue's two: every stored turn by what became of it, and how many wait. A scheduled turn is one per row — a
       sleeping burst of three is three — so scheduled minus resumed, superseded and expired is what the gauge holds. */
    auto& deferred = prometheus::BuildCounter()
                         .Name("turn_deferred_total")
                         .Help("Stored deferred turns by outcome: scheduled, resumed, superseded, expired or failed")
                         .Register(*impl->registry);
    for (const auto status : kDeferredStatuses) {
        impl->deferred.at(static_cast<std::size_t>(status)) = &deferred.Add({{"status", label(status)}});
    }
    impl->deferred_pending = &prometheus::BuildGauge()
                                  .Name("deferred_turns_pending")
                                  .Help("Messages waiting in the deferred queue after a schedule tick read it")
                                  .Register(*impl->registry)
                                  .Add({});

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

void Telemetry::observe_tool_rounds(std::size_t rounds) {
    impl_->llm_tool_rounds->Observe(static_cast<double>(rounds));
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

void Telemetry::mood_update(core::MoodLabel label) {
    impl_->mood_updates.at(static_cast<std::size_t>(label))->Increment();
}

void Telemetry::mood_state_load() {
    impl_->mood_loads->Increment();
}

void Telemetry::proactive_attempt() {
    impl_->proactive_attempts->Increment();
}

void Telemetry::proactive_suppressed(core::ProactiveSuppression reason) {
    impl_->proactive_suppressed.at(static_cast<std::size_t>(reason))->Increment();
}

void Telemetry::proactive_sent() {
    impl_->proactive_sent->Increment();
}

void Telemetry::activity_state(core::ActivityState state) {
    impl_->activity_states.at(static_cast<std::size_t>(state))->Increment();
}

void Telemetry::turn_deferred(core::DeferredStatus status) {
    impl_->deferred.at(static_cast<std::size_t>(status))->Increment();
}

void Telemetry::set_deferred_pending(std::size_t turns) {
    impl_->deferred_pending->Set(static_cast<double>(turns));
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
