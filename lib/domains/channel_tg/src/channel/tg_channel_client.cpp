/** @file tg_channel_client.cpp The TDLib client snapshot and the marks: the terminal report, the authorization mark,
    the connect window and the sender-bucket pruning. */

#include "channel/tg_channel_impl.hpp"

#include "core/events/channel.hpp"
#include "telemetry/logger.hpp"

#include <chrono>
#include <memory>
#include <mutex>
#include <string>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::channel_tg {

std::shared_ptr<ITdClient> TgChannel::client_snapshot() const {
    std::scoped_lock lock(client_mutex_);
    return client_;
}

void TgChannel::set_client(std::shared_ptr<ITdClient> client) {
    std::scoped_lock lock(client_mutex_);
    client_ = std::move(client);
}

void TgChannel::arm_connect_deadline() {
    connect_deadline_at_ = now() + std::chrono::seconds(config_.connect_timeout_sec);
}

void TgChannel::report_terminal(core::ErrorCode code, std::string message) {
    /* shutdown_requested_ is checked before accepting_ because it is set earlier: a TDLib close can arrive while
       stop() is still waiting for a start() in flight, before the inbound flag is cleared. */
    if (shutdown_requested_ || !accepting_ || terminal_reported_.exchange(true)) return;
    /* The trace is drawn here: a terminal failure with no request behind it (the socket, TDLib closing) would
       otherwise reach the log and the app under the empty id an unstamped event carries. */
    const core::Error err(code, std::move(message), trace_id_fn_());
    tel::Critical("channel_tg: terminal state error_code={} ({}): {}", static_cast<int>(err.code), err.code_name(),
                  err.message);
    core::channel::ChannelErrorEvent evt;
    evt.trace_id = err.trace_id;
    evt.code = err.code;
    evt.message = err.message;
    bus_->publish(evt);
}

void TgChannel::mark_authorized(bool value) {
    is_authorized_ = value;
    telemetry_->set_authorized(value);
}

void TgChannel::prune_sender_buckets() {
    sender_limiter_.retain_if([this](core::UserId uid) { return roster_.is_admitted(uid); });
}

} // namespace aw::smlq_sfw::channel_tg
