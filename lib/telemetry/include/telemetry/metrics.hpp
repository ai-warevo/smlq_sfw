#ifndef TELEMETRY_METRICS_HPP
#define TELEMETRY_METRICS_HPP

#include "core/error.hpp"
#include "core/telemetry/itelemetry.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <expected>
#include <memory>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::telemetry {

/* Process health snapshot source: lock-free, written by domains, read by the HTTP exposer. */
class HealthState {
public:
    void set_authorized(bool value) noexcept { authorized_ = value; }
    void set_connected(bool value) noexcept { connected_ = value; }
    void stamp_received() noexcept { last_received_ = unix_now(); }
    void stamp_sent() noexcept { last_sent_ = unix_now(); }

    [[nodiscard]] bool authorized() const noexcept { return authorized_; }
    [[nodiscard]] bool connected() const noexcept { return connected_; }
    [[nodiscard]] double uptime_seconds() const noexcept {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - started_).count();
    }
    /* Unix seconds; 0 = never. */
    [[nodiscard]] std::int64_t last_received() const noexcept { return last_received_; }
    [[nodiscard]] std::int64_t last_sent() const noexcept { return last_sent_; }

private:
    static std::int64_t unix_now() noexcept {
        return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
            .count();
    }

    std::chrono::steady_clock::time_point started_ = std::chrono::steady_clock::now();
    std::atomic<bool> authorized_{false};
    std::atomic<bool> connected_{false};
    std::atomic<std::int64_t> last_received_{0};
    std::atomic<std::int64_t> last_sent_{0};
};

/**
 * Prometheus metrics + health, served over HTTP on `bind` ("host:port"):
 *   /metrics  all metrics and health gauges
 *   /health   health gauges only; container health checks grep `tg_health_authorized 1` and
 *             `tg_health_connected 1` — authorized alone is true for a session whose network is blocked
 */
class Telemetry final : public core::ITelemetry {
public:
    /* config_invalid when the address cannot be bound. */
    static std::expected<std::unique_ptr<Telemetry>, core::Error> create(std::string_view bind);
    ~Telemetry() override;

    void set_authorized(bool authorized) override;
    void set_connection_state(core::ConnectionState state) override;
    void message_received(core::ReceiveStatus status) override;
    void message_sent(core::SendStatus status) override;
    void observe_processing(std::chrono::duration<double> elapsed) override;

    /* Prometheus text exposition of /metrics; for tests. */
    [[nodiscard]] std::string render() const;
    [[nodiscard]] const HealthState& health() const noexcept;

private:
    struct Impl;
    explicit Telemetry(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> impl_;
};

} // namespace aw::smlq_sfw::telemetry

#endif // TELEMETRY_METRICS_HPP
