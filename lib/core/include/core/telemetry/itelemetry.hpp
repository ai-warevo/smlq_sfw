#ifndef CORE_TELEMETRY_ITELEMETRY_HPP
#define CORE_TELEMETRY_ITELEMETRY_HPP

#include <chrono>
#include <cstdint>

namespace aw::smlq_sfw::core {

/* Label values are enums, never strings: the label set is bounded at compile time and can not carry chat or
   user ids. `accepted` = published to the bus, `filtered` = dropped by allowlist/dedupe/rate limit/empty text. */
enum class ReceiveStatus : std::uint8_t { accepted, filtered };
/* `dropped` = skipped before reaching Telegram (not authorized). */
enum class SendStatus : std::uint8_t { ok, error, dropped };
/* The transport's reachability, independent of the session: an authorised session whose socket cannot reach
   Telegram is `connecting` (or `waiting`), never `ready`. Only `ready` means messages can flow. */
enum class ConnectionState : std::uint8_t { waiting, connecting, ready };

/**
 * Domains report health and metrics through this interface; telemetry implements it. Every method is a no-op by
 * default, so the base class doubles as the "telemetry disabled" implementation and tests need no fake.
 * Implementations must be thread-safe: calls arrive from the TDLib receive thread and coroutine threads.
 */
class ITelemetry {
public:
    ITelemetry() = default;
    virtual ~ITelemetry() = default;
    ITelemetry(const ITelemetry&) = delete;
    ITelemetry& operator=(const ITelemetry&) = delete;

    virtual void set_authorized(bool /*authorized*/) {}
    virtual void set_connection_state(ConnectionState /*state*/) {}
    /* `accepted` also stamps the last-received time. */
    virtual void message_received(ReceiveStatus /*status*/) {}
    /* `ok` also stamps the last-sent time. */
    virtual void message_sent(SendStatus /*status*/) {}
    /* Brain handling time: message received -> reply published. */
    virtual void observe_processing(std::chrono::duration<double> /*elapsed*/) {}
};

} // namespace aw::smlq_sfw::core

#endif // CORE_TELEMETRY_ITELEMETRY_HPP
