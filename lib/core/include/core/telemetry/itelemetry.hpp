/** @file itelemetry.hpp ITelemetry, the metrics and health contract a domain reports through: label values are
    enums, because the label set is bounded at compile time and may carry no chat or user id, every method is a
    no-op by default so the base class doubles as the disabled implementation, and an implementation must be
    thread-safe — calls arrive from the TDLib receive thread and from coroutine threads. */

#ifndef CORE_TELEMETRY_ITELEMETRY_HPP
#define CORE_TELEMETRY_ITELEMETRY_HPP

#include <chrono>
#include <cstddef>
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
/* The outcome of one `ILLMClient::generate` call, by the `core::ErrorCode` it came back with. The client's own
   retries are one request: the caller sees only the final outcome. */
enum class LlmStatus : std::uint8_t { ok, unavailable, timeout, rate_limited, invalid_response };
/* Why Brain's runner never passed a message on: `lane_full` = `max_waiting_chats` chats already wait and this one is
   not the husband's; `inflight` = `max_inflight` messages are already held. */
enum class BrainDropReason : std::uint8_t { lane_full, inflight };
/* The outcome of one memory-store call; `error` is the failure the store logged and counted. */
enum class MemoryStatus : std::uint8_t { ok, error };
/* What SQLite refused, for `sqlite_errors_total`: `busy` = locked/busy past the timeout, `schema` = open, migrate
   or corruption, `query` = any other statement failure. */
enum class SqliteErrorKind : std::uint8_t { busy, schema, query };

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
    /* `ok` also stamps the last-ok time. */
    virtual void llm_request(LlmStatus /*status*/) {}
    /* The generate call alone: typing indicator and presence pause excluded, the client's retries included. */
    virtual void observe_llm_generation(std::chrono::duration<double> /*elapsed*/) {}
    /* Chats waiting for Brain's one lane: the waiting batches, not the messages in them. */
    virtual void set_waiting_chats(std::size_t /*chats*/) {}
    /* One message the runner dropped; the reason names the bound that refused it. */
    virtual void brain_message_dropped(BrainDropReason /*reason*/) {}
    /* One `IMemoryStore` call, by its outcome; the store reports after it logged the failure. */
    virtual void memory_save(MemoryStatus /*status*/) {}
    virtual void memory_read(MemoryStatus /*status*/) {}
    virtual void memory_delete(MemoryStatus /*status*/) {}
    /* One SQLite refusal, by what it was; the count and the `Error` line name the same event. */
    virtual void sqlite_error(SqliteErrorKind /*kind*/) {}
};

} // namespace aw::smlq_sfw::core

#endif // CORE_TELEMETRY_ITELEMETRY_HPP
