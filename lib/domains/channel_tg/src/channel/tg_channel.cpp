/** @file tg_channel.cpp TgChannel's lifecycle and receive loop: start/stop_accepting/stop, open(), the thread and
    its exception boundary, the bounded shutdown steps, the terminal and authorization marks, the factories and the
    console sources they wire. */

#include "channel_tg/tg_channel.hpp"

#include "inbound/roster.hpp"
#include "channel/tg_channel_impl.hpp"

#include "core/error.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "platform/console_line.hpp"
#include "platform/private_dir.hpp"
#include "platform/secret_string.hpp"
#include "platform/terminal_echo.hpp"
#include "qr/qr_code.hpp"
#include "telemetry/logger.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/event_bus.hpp>
#include <fmt/core.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::channel_tg {

using aw::smlq_sfw::core::ChatId;
using aw::smlq_sfw::core::TraceId;

namespace {

namespace platform = aw::smlq_sfw::platform;

/* The operator's QR: the code, then the plain link under it as the fallback for a terminal that cannot show the
   half blocks or a scanner that will not read them. Both go to stderr — the operator's channel — and never to
   tel::*: the link is a bearer credential, whoever opens it first is the account this client is authorized as,
   and the log is persisted and shipped. The encoder is the qr domain's; the wording here is Telegram's.
   Returns 0 when a QR was drawn, 1 when only the link could be printed (no QR version holds it). */
int print_login_qr(const std::string& link) {
    const auto code = qr::encode_qr(link);
    std::cerr << "\n[AUTH] Scan this QR in Telegram: Settings → Devices → Link Desktop Device\n";
    if (code.size == 0) {
        std::cerr << "[AUTH] Or open: " << link << "\n\n";
        return 1;
    }
    std::cerr << qr::render_qr(code) << "\n[AUTH] Or open: " << link << "\n\n";
    return 0;
}

/* Production credential source: the operator's terminal. Prompts go to stderr — the operator's channel, same as the
   QR fallback — and the answer goes only to TDLib, never to the log, in the container whose destructor wipes it. */
std::optional<platform::SecretString> console_auth_input(AuthCredential kind, std::stop_token stop) {
    const bool password = kind == AuthCredential::password;
    std::cerr << (password ? "[AUTH] Enter 2FA password: " : "[AUTH] Enter SMS/Telegram code: ");
    std::optional<platform::SecretString> value;
    {
        const platform::ScopedEchoOff quiet(password);
        value = platform::read_console_line(stop);
    }
    if (value && password) std::cerr << '\n'; /* the un-echoed Enter leaves the prompt line open */
    return value;
}

} // namespace

TgChannel::TgChannel(std::shared_ptr<aw::tobus::IEventBus> bus, core::TelegramConfig config,
                     std::shared_ptr<core::ITelemetry> telemetry, qr_renderer_fn qr_renderer, auth_input_fn auth_input,
                     td_client_fn td_client_factory, steady_clock_fn clock, trace_id_fn trace_id,
                     std::chrono::milliseconds shutdown_step_timeout)
    : bus_(std::move(bus)),
      telemetry_(std::move(telemetry)),
      config_(std::move(config)),
      qr_renderer_(std::move(qr_renderer)),
      td_client_factory_(std::move(td_client_factory)),
      prompt_thread_(std::move(auth_input)),
      shutdown_step_timeout_(shutdown_step_timeout),
      now_fn_(std::move(clock)),
      trace_id_fn_(std::move(trace_id)),
      outbound_limiter_(config_, now_fn_),
      sender_limiter_(config_, now_fn_),
      roster_(config_) {}

TgChannel::~TgChannel() {
    /* Subscriptions go first: a handler must never run against a member being destroyed, and the bus may deliver
       until the handle is gone. The loop then closes TDLib within its budgets as it would for stop(), without the
       lifecycle bookkeeping. */
    send_sub_.reset();
    typing_sub_.reset();
    accepting_ = false;
    closing_ = true;
    prompt_thread_.stop();
    if (receive_thread_.joinable()) {
        tel::Debug("channel_tg: destructor joining receive_thread");
        receive_thread_.join();
    }
    if (client_snapshot()) {
        tel::Warn("channel_tg: stop() was never called — TDLib client destroyed by the destructor");
    }
    set_client(nullptr);
    /* The config's own copies die here, after the threads and the client that read them: a plain std::string
       holding a secret is wiped by its owner, and this copy lived as long as the channel. */
    platform::wipe_string(config_.api_hash);
    platform::wipe_string(config_.phone);
    platform::wipe_string(config_.proxy);
    platform::wipe_string(config_.tdlib_db_key);
}

aw::tpl::threading::tasks::Task<void> TgChannel::start() {
    {
        std::scoped_lock lock(lifecycle_mutex_);
        if (lifecycle_ != Lifecycle::idle) {
            tel::Warn("channel_tg: start() ignored — channel is {}; a channel starts once", name(lifecycle_));
            co_return;
        }
        lifecycle_ = Lifecycle::starting;
    }
    try {
        open();
        subscribe_to_commands();
        /* Inside the try because it is the last step a stop() may be waiting on: reaching it means the channel is
           fully up. */
        set_lifecycle(Lifecycle::running);
    } catch (...) {
        /* Whatever open() got as far as starting is torn down in the destructor's order — the subscriptions, the
           prompt thread, then the loop that closes TDLib within its budgets — so that idle really means nothing
           runs: a stop() joins at once instead of waiting for a start that will not complete, and the client is not
           left to a destructor that would close it unbounded. A failure here cannot be repaired either way: the
           throw goes on to the caller. */
        send_sub_.reset();
        typing_sub_.reset();
        prompt_thread_.stop();
        closing_ = true;
        if (receive_thread_.joinable()) receive_thread_.join();
        set_client(nullptr);
        set_lifecycle(Lifecycle::idle);
        throw;
    }
    co_return;
}

void TgChannel::stop_accepting() {
    {
        std::scoped_lock lock(lifecycle_mutex_);
        if (lifecycle_ != Lifecycle::running) {
            tel::Warn("channel_tg: stop_accepting() ignored — channel is {}", name(lifecycle_));
            return;
        }
        lifecycle_ = Lifecycle::quiescing;
    }
    tel::Info("channel_tg: quiescing — no new message is accepted; commands still are");
    accepting_ = false;
}

aw::tpl::threading::tasks::Task<void> TgChannel::stop() {
    /* The earliest point the shutdown is on purpose: a TDLib close from here on is the consequence of this call, not
       a failure, and so is one that arrives while this call is still waiting for a start() in flight below — which is
       where the close would otherwise be reported and turn a SIGTERM into a non-zero exit. */
    shutdown_requested_ = true;
    {
        std::unique_lock lock(lifecycle_mutex_);
        /* A start() in flight owns the thread handle until it returns; a stop() in flight does the teardown. */
        lifecycle_cv_.wait(lock,
                           [this]() { return lifecycle_ != Lifecycle::starting && lifecycle_ != Lifecycle::stopping; });
        if (lifecycle_ == Lifecycle::stopped) {
            tel::Warn("channel_tg: stop() ignored — channel is already stopped");
            co_return;
        }
        lifecycle_ = Lifecycle::stopping;
    }

    tel::Info("channel_tg: stopping");
    accepting_ = false;

    /* First, so no new delivery enters send() while the client is being torn down. */
    send_sub_.reset();
    typing_sub_.reset();

    /* Before closing_, so a prompt still waiting for the operator cannot send a code after the close. */
    prompt_thread_.stop();

    closing_ = true;
    if (receive_thread_.joinable()) {
        tel::Debug("channel_tg: joining receive_thread");
        receive_thread_.join();
    }
    const bool had_client = client_snapshot() != nullptr;
    set_client(nullptr);
    if (had_client) tel::Info("channel_tg: TDLib client destroyed");
    /* Nothing more can arrive or be sent: an orderly fact for consumers, distinct from ChannelErrorEvent. Everything
       this call had to do is done before it is published, and the lifecycle is told last, so a second concurrent
       stop() waiting on the condition variable returns only once the channel is really torn down. */
    bus_->publish(core::channel::ChannelStoppedEvent{});
    tel::Info("channel_tg: stopped");
    set_lifecycle(Lifecycle::stopped);
    co_return;
}

void TgChannel::subscribe_to_commands() {
    send_sub_ = bus_->subscribe<core::channel::SendMessageCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [this](core::channel::SendMessageCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
            tel::Debug("channel_tg: SendMessageCommand trace={} chat={}", cmd.trace_id, cmd.message.chat_id);
            send(std::move(cmd.message), std::move(cmd.trace_id));
            co_return;
        });
    typing_sub_ = bus_->subscribe<core::channel::SendTypingCommand>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [this](core::channel::SendTypingCommand cmd) -> aw::tpl::threading::tasks::Task<void> {
            tel::Trace("channel_tg: SendTypingCommand trace={} chat={}", cmd.trace_id, cmd.chat_id);
            send_typing(cmd.chat_id, std::move(cmd.trace_id));
            co_return;
        });
}

void TgChannel::set_lifecycle(Lifecycle s) {
    {
        std::scoped_lock lock(lifecycle_mutex_);
        lifecycle_ = s;
    }
    lifecycle_cv_.notify_all();
}

void TgChannel::open() {
    is_running_ = true;
    /* Armed before the first update: a TDLib that never reports a connection state is as unreachable as one
       that reports `connecting` forever. */
    connect_deadline_at_ = now() + std::chrono::seconds(config_.connect_timeout_sec);
    connect_windows_spent_ = 0;
    telemetry_->set_connection_state(core::ConnectionState::connecting);

    tel::Info("channel_tg: starting, db={}", config_.tdlib_db_path);

    /* The directory holds the account's authorisation key, so it is the owner's alone — create_directories by
     * itself would leave it at the umask's 0755 (POSIX) or under whatever the parent grants (Windows). Failure is
     * reported through the error code (a path below a regular file, a read-only parent): check it, or the start
     * would continue and fail later inside TDLib with a message that names neither the path nor the cause.
     * Anything here may throw; app maps it to exit 3. */
    auto dir = platform::ensure_private_directory(config_.tdlib_db_path);
    if (!dir) {
        constexpr core::ErrorCode kCode = core::ErrorCode::storage_unavailable;
        tel::Critical("channel_tg: cannot prepare tdlib db directory '{}' [{}]: {}", config_.tdlib_db_path,
                      core::Error{kCode, ""}.code_name(), dir.error().message());
        throw std::runtime_error(fmt::format("tdlib db directory '{}' cannot be prepared: {}", config_.tdlib_db_path,
                                             dir.error().message()));
    }
    if (dir->tightened) {
        tel::Warn("channel_tg: tdlib db directory '{}' was accessible to others — restricted to its owner",
                  config_.tdlib_db_path);
    }
    tel::Debug("channel_tg: tdlib db directory ready created={} path={}", dir->created, config_.tdlib_db_path);

    /* The key TDLib encrypts the session with, decoded once here and sent with the parameters. Unreachable
     * after core's validation; fail closed like any other start failure. The key itself is never logged, only
     * its length. */
    if (config_.tdlib_db_key.empty()) {
        tel::Warn("channel_tg: telegram.tdlib_db_key is empty — the session in '{}' is protected by the file "
                  "mode alone, since TDLib then encrypts with a key published in its source; set a key from "
                  "`openssl rand -hex 32` before the first login",
                  config_.tdlib_db_path);
    } else if (auto key = core::parse_tdlib_db_key(config_.tdlib_db_key); !key) {
        tel::Critical("channel_tg: telegram.tdlib_db_key is invalid: {}", key.error());
        throw std::runtime_error(key.error());
    } else {
        /* The decoded bytes are the only copy the channel keeps; the hex in config_ is never needed again. */
        db_key_ = platform::SecretString{std::move(*key)};
        platform::wipe_string(config_.tdlib_db_key);
        tel::Info("channel_tg: tdlib session database encrypted ({}-byte key)", db_key_.view().size());
    }

    /* The proxy link is parsed before the client exists: a start that cannot go through it must not own one. */
    auto proxy = parse_proxy();

    if (!client_snapshot()) set_client(td_client_factory_());
    apply_proxy(std::move(proxy));

    /* Kickstart TDLib auth flow — without an initial request, no updates arrive */
    send_tracked_request(RequestKind::authorization_state, {}, 0, td_api::make_object<td_api::getAuthorizationState>());
    tel::Debug("channel_tg: sent getAuthorizationState to kickstart TDLib");

    /* Start receive loop in a dedicated thread — TDLib requires single-threaded receive() */
    receive_thread_ = std::thread([this]() {
        tel::Debug("channel_tg: receive_loop started thread_id={}",
                   std::hash<std::thread::id>{}(std::this_thread::get_id()));
        while (is_running_) {
            /* What the failure log names when the iteration throws: the response being handled, 0 and 0
               between two responses. */
            std::uint64_t req_id = 0;
            std::int32_t object_id = 0;
            /* The thread's exception boundary. Nothing a handler or the bus throws may leave this thread: that
               would end the process without a log line, without closing TDLib, and before the next update. */
            try {
                receive_one(req_id, object_id);
            } catch (const std::exception& e) {
                iteration_failed(req_id, object_id, e.what());
            } catch (...) {
                iteration_failed(req_id, object_id, "unknown exception");
            }
            /* Last thing in the iteration and outside the boundary of what it received, but not without one of its
               own: everything received has been applied to the pending sends and the auth state before the shutdown
               decides on them, and whatever the iteration did — threw included — the shutdown must progress, or
               stop() would join a loop that never exits. */
            shutdown_step();
        }
        tel::Debug("channel_tg: receive_loop exited");
        /* A dead receive loop can no longer serve the session, whatever TDLib last reported. */
        mark_authorized(false);
    });
}

void TgChannel::receive_one(std::uint64_t& req_id, std::int32_t& object_id) {
    if (contacts_retry_at_ != SteadyClock::time_point{} && now() >= contacts_retry_at_) {
        contacts_retry_at_ = {};
        load_contacts();
    }
    /* Checked on the receive thread, against the injected clock: a blocked network is terminal, with
       the operator action in the message, instead of a bot that looks alive and never answers. Not once
       inbound traffic has ended: the socket is about to be closed on purpose. */
    if (accepting_ && connect_deadline_at_ != SteadyClock::time_point{} && now() >= connect_deadline_at_) {
        /* One window expired. TDLib reconnects on its own, so a retry is simply another window; a blip
           costs one, a blocked network spends the whole budget. The last window is terminal. */
        ++connect_windows_spent_;
        if (connect_windows_spent_ >= config_.connect_attempts) {
            connect_deadline_at_ = {};
            tel::Critical("channel_tg: Telegram unreachable — not connected {}s after the last state "
                          "change, {} windows spent (authorized from disk; the socket never reached ready)",
                          config_.connect_timeout_sec, config_.connect_attempts);
            report_terminal(core::ErrorCode::channel_connection_fail,
                            fmt::format("Telegram unreachable from this network: not connected {}s after "
                                        "the last state change, {} attempts. The session is authorized, so {}",
                                        config_.connect_timeout_sec, config_.connect_attempts, unreachable_hint()));
        } else {
            tel::Warn("channel_tg: not connected after {}s, attempt {}/{} — giving the socket another "
                      "window",
                      config_.connect_timeout_sec, connect_windows_spent_, config_.connect_attempts);
            arm_connect_deadline();
        }
    }

    /* receive() blocks up to 0.1s — keeps the loop responsive without spin. One snapshot of the client per
       iteration: the loop is the thread that owns it, but reading it under the guard is what every reader does, and a
       null snapshot means the channel has no client to receive from. */
    const auto client = client_snapshot();
    if (!client) return;
    auto response = client->receive(0.1);
    if (!response.object) return;
    req_id = response.request_id;
    object_id = response.object->get_id();
    if (req_id == 0) {
        handle_update_impl(std::move(response.object));
    } else {
        handle_query_response(req_id, std::move(response.object));
    }
    /* Handled cleanly, so the next failure starts a new streak. An idle receive deliberately does not count as
       success: a bus that refuses every event must reach the limit however sparse the traffic is. */
    receive_failures_ = 0;
}

void TgChannel::iteration_failed(std::uint64_t req_id, std::int32_t object_id, std::string_view what) {
    constexpr core::ErrorCode kCode = core::ErrorCode::bus_publish_fail;
    ++receive_failures_;
    tel::Error("channel_tg: receive iteration failed error_code={} ({}) req={} object_id={} failure {}/{}: {}",
               static_cast<int>(kCode), core::Error{kCode, ""}.code_name(), req_id, object_id, receive_failures_,
               config_.receive_failure_limit, what);
    if (receive_failures_ != config_.receive_failure_limit) return;
    report_terminal(kCode, fmt::format("{} receive iterations in a row failed, the last while handling req={} "
                                       "object_id={}: {} — the channel cannot deliver Telegram traffic; the "
                                       "process exits so the supervisor's restart is the next attempt",
                                       config_.receive_failure_limit, req_id, object_id, what));
}

std::size_t TgChannel::pending_sends() {
    return request_tracker_.count(RequestKind::send_message) + inflight_sends_.size();
}

void TgChannel::shutdown_step() noexcept {
    if (!closing_ || !is_running_) return;
    /* Its own boundary: the tracker's map and the client's send can throw, and a throw here would leave a
       std::thread, ending the process without a log line and without closing TDLib. A close that cannot be sent is
       the end of what the loop waits for, so it stops and stop() joins it. */
    try {
        const auto t = now();
        if (!close_sent_) {
            if (!closing_seen_) {
                closing_seen_ = true;
                sends_deadline_at_ = t + shutdown_step_timeout_;
                if (const auto n = pending_sends(); n > 0) {
                    tel::Info("channel_tg: {} send(s) pending — waiting up to {}ms before the close", n,
                              shutdown_step_timeout_.count());
                }
            }
            const auto n = pending_sends();
            if (n > 0 && t < sends_deadline_at_) return;
            if (n > 0) {
                tel::Error("channel_tg: {} send(s) still without an outcome after {}ms — closing TDLib anyway", n,
                           shutdown_step_timeout_.count());
            }
            tel::Info("channel_tg: closing TDLib");
            close_sent_ = true;
            close_deadline_at_ = t + shutdown_step_timeout_;
            send_tracked_request(RequestKind::close, {}, 0, td_api::make_object<td_api::close>());
            return;
        }
        if (t >= close_deadline_at_) {
            tel::Error("channel_tg: TDLib did not confirm close within {}ms — stopping the receive loop anyway",
                       shutdown_step_timeout_.count());
            is_running_ = false;
        }
    } catch (const std::exception& e) {
        tel::Error("channel_tg: shutdown step failed: {}", e.what());
        is_running_ = false;
    } catch (...) {
        tel::Error("channel_tg: shutdown step failed with an unknown exception");
        is_running_ = false;
    }
}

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

std::unique_ptr<aw::smlq_sfw::core::channel::IChannel> create_channel(std::shared_ptr<aw::tobus::IEventBus> bus,
                                                                      const aw::smlq_sfw::core::TelegramConfig& config,
                                                                      std::shared_ptr<core::ITelemetry> telemetry) {
    return make_channel(std::move(bus), config, std::move(telemetry), print_login_qr, console_auth_input,
                        make_td_client, {}, core::make_random_trace_id_fn());
}

std::unique_ptr<aw::smlq_sfw::core::channel::IChannel>
make_channel(std::shared_ptr<aw::tobus::IEventBus> bus, const aw::smlq_sfw::core::TelegramConfig& config,
             std::shared_ptr<core::ITelemetry> telemetry, qr_renderer_fn qr_renderer, auth_input_fn auth_input,
             td_client_fn td_client, steady_clock_fn clock, trace_id_fn trace_id,
             std::chrono::milliseconds shutdown_step_timeout) {
    return std::make_unique<TgChannel>(std::move(bus), config, std::move(telemetry), std::move(qr_renderer),
                                       std::move(auth_input), std::move(td_client), std::move(clock),
                                       std::move(trace_id), shutdown_step_timeout);
}

} // namespace aw::smlq_sfw::channel_tg
