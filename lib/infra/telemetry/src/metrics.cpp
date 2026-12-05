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
        return families;
    }

private:
    const HealthState& state_;
};

constexpr std::array<core::ReceiveStatus, 2> kReceiveStatuses{core::ReceiveStatus::accepted,
                                                              core::ReceiveStatus::filtered};
constexpr std::array<core::SendStatus, 3> kSendStatuses{core::SendStatus::ok, core::SendStatus::error,
                                                        core::SendStatus::dropped};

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

} // namespace

struct Telemetry::Impl {
    HealthState health;
    std::shared_ptr<prometheus::Registry> registry = std::make_shared<prometheus::Registry>();
    std::shared_ptr<HealthCollectable> health_collectable = std::make_shared<HealthCollectable>(health);
    std::array<prometheus::Counter*, kReceiveStatuses.size()> received{};
    std::array<prometheus::Counter*, kSendStatuses.size()> sent{};
    prometheus::Histogram* processing = nullptr;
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
    impl->processing =
        &prometheus::BuildHistogram()
             .Name("tg_message_processing_seconds")
             .Help("Brain handling time: message received to reply published")
             .Register(*impl->registry)
             .Add({}, std::vector<double>{0.001, 0.005, 0.01, 0.025, 0.05, 0.1, 0.25, 0.5, 1.0, 2.5, 5.0, 10.0});

    try {
        impl->exposer = std::make_unique<prometheus::Exposer>(std::string(bind));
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
