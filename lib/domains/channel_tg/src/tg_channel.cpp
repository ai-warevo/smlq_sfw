#include "channel_tg/tg_channel.hpp"

#include "tg_channel_factory.hpp"

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/error.hpp"
#include "platform/console_line.hpp"
#include "platform/private_dir.hpp"
#include "platform/terminal_echo.hpp"
#include "qr/qr_code.hpp"
#include "smlq_sfw/build_info.hpp"
#include "telemetry/logger.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <aw/tobus/event_bus.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>

#include <algorithm>
#include <atomic>
#include <charconv>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <ctre.hpp>
#include <cstdint>
#include <deque>
#include <fmt/core.h>

#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace td_api = td::td_api;
namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::channel_tg {

using aw::smlq_sfw::core::ChatId;
using aw::smlq_sfw::core::MessageId;
using aw::smlq_sfw::core::TraceId;
using aw::smlq_sfw::core::UserId;

namespace {

namespace platform = aw::smlq_sfw::platform;

using SteadyClock = std::chrono::steady_clock;

/* Classic token bucket; time is injected so tests stay deterministic. Not thread-safe by itself. */
class TokenBucket {
public:
    explicit TokenBucket(core::RateLimit limit, SteadyClock::time_point now)
        : limit_(limit),
          tokens_(limit.burst),
          last_(now) {}

    /* Returns std::nullopt when a token was taken, otherwise the wait until one is available. */
    std::optional<std::chrono::milliseconds> try_acquire(SteadyClock::time_point now) {
        const double elapsed = std::chrono::duration<double>(now - last_).count();
        if (elapsed > 0) {
            tokens_ = std::min(limit_.burst, tokens_ + (elapsed * limit_.refill_per_sec));
            last_ = now;
        }
        if (tokens_ >= 1.0) {
            tokens_ -= 1.0;
            return std::nullopt;
        }
        if (limit_.refill_per_sec <= 0) return std::chrono::milliseconds::max();
        return std::chrono::milliseconds(static_cast<std::int64_t>((1.0 - tokens_) / limit_.refill_per_sec * 1000.0) +
                                         1);
    }

private:
    core::RateLimit limit_;
    double tokens_;
    SteadyClock::time_point last_;
};

/* Parses "Too Many Requests: retry after N"; falls back to 30s when the number is missing. */
std::chrono::seconds parse_retry_after(const std::string& message) {
    constexpr std::string_view kMarker = "retry after ";
    constexpr int kDefaultSeconds = 30;
    int seconds = kDefaultSeconds;
    if (const auto pos = message.find(kMarker); pos != std::string::npos) {
        const char* first = message.data() + pos + kMarker.size();
        const char* last = message.data() + message.size();
        int parsed = 0;
        if (const auto [ptr, ec] = std::from_chars(first, last, parsed); ec == std::errc{} && parsed > 0) {
            seconds = parsed;
        }
    }
    return std::chrono::seconds(seconds);
}

/* Telegram's per-message text limit: TDLib's message_text_length_max option. */
constexpr std::size_t kMaxMessageTextLength = 4096;

/* Cuts text into consecutive parts of at most kMaxMessageTextLength characters, never inside a code point. Telegram
   counts UTF-16 code units (its entity offsets are in them), so that is what is counted here: the same as code
   points for everything but emoji and other astral characters, and where the two differ this cuts earlier, never
   later. Text within the limit is one part. */
std::vector<std::string> split_message_text(std::string_view text) {
    std::vector<std::string> parts;
    const auto* bytes = text.data();
    std::size_t begin = 0;
    std::size_t length = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto byte = static_cast<unsigned char>(bytes[i]);
        if ((byte & 0xC0) == 0x80) continue; /* a continuation byte belongs to the code point before it */
        const std::size_t units = (byte & 0xF8) == 0xF0 ? 2 : 1; /* astral: a surrogate pair in UTF-16 */
        if (length + units > kMaxMessageTextLength) {
            parts.emplace_back(text.substr(begin, i - begin));
            begin = i;
            length = 0;
        }
        length += units;
    }
    parts.emplace_back(text.substr(begin));
    return parts;
}

/* Telegram's answers to a mistyped credential, plus a flood wait, which only means the operator has to let the
   prompt sit until the cooldown in the log has passed. An expired code or anything else needs a restart, not a
   retyping. */
bool is_retryable_auth_error(const td_api::error& err) {
    return err.code_ == 429 || err.message_ == "PHONE_CODE_INVALID" || err.message_ == "PASSWORD_HASH_INVALID";
}

/* Exact match for ^tg://login\?token=[A-Za-z0-9_-]+$ (ctre::match is a full match). The link is network input that
   ends up in another program's argument vector, so the token is the only part allowed to vary and only in base64url.
   The dash is escaped because ctre, unlike PCRE, rejects a bare "-" right before "]" at compile time. */
bool is_valid_tg_login_link(std::string_view link) {
    return static_cast<bool>(ctre::match<R"(tg://login\?token=[A-Za-z0-9_\-]+)">(link));
}

/* TDLib's connection state for the log: the five states of connectionState, by name. */
std::string_view connection_state_name(const td_api::ConnectionState& state) {
    switch (state.get_id()) {
    case td_api::connectionStateWaitingForNetwork::ID:
        return "waitingForNetwork";
    case td_api::connectionStateConnectingToProxy::ID:
        return "connectingToProxy";
    case td_api::connectionStateConnecting::ID:
        return "connecting";
    case td_api::connectionStateUpdating::ID:
        return "updating";
    case td_api::connectionStateReady::ID:
        return "ready";
    default:
        return "unknown";
    }
}

/* The four chat types and the three user types of td_api for the log: what the filter drops by is named. */
std::string_view chat_type_name(std::int32_t type_id) {
    switch (type_id) {
    case td_api::chatTypePrivate::ID:
        return "private";
    case td_api::chatTypeBasicGroup::ID:
        return "basicGroup";
    case td_api::chatTypeSupergroup::ID:
        return "supergroup";
    case td_api::chatTypeSecret::ID:
        return "secret";
    default:
        return "unknown";
    }
}

std::string_view user_type_name(std::int32_t type_id) {
    switch (type_id) {
    case td_api::userTypeRegular::ID:
        return "regular";
    case td_api::userTypeBot::ID:
        return "bot";
    case td_api::userTypeDeleted::ID:
        return "deleted";
    default:
        return "unknown";
    }
}

/* `ready` and `updating` both mean the socket to Telegram is established: updating is "connected, downloading
   the delta". Messages flow in both, and a healthy connection flips between them constantly. */
bool connection_is_established(std::int32_t state_id) {
    return state_id == td_api::connectionStateReady::ID || state_id == td_api::connectionStateUpdating::ID;
}

/* The configured proxy as TDLib wants it. core validated the link's shape; TDLib validates what it means (the
   secret's bytes, the server name) when it answers addProxy. */
td_api::object_ptr<td_api::proxy> make_td_proxy(const core::ProxyConfig& proxy) {
    td_api::object_ptr<td_api::ProxyType> type;
    if (proxy.kind == core::ProxyConfig::Kind::mtproto) {
        type = td_api::make_object<td_api::proxyTypeMtproto>(proxy.secret);
    } else {
        type = td_api::make_object<td_api::proxyTypeSocks5>(proxy.username, proxy.password);
    }
    return td_api::make_object<td_api::proxy>(proxy.server, proxy.port, std::move(type));
}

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

/* Zeroes a buffer we own before releasing it. Volatile stores are the portable way to keep the optimizer from
   eliding the writes. ponytail: bytes already in the tty buffer and TDLib's copy are out of reach — add
   explicit_bzero/mlock only if memory scraping enters the threat model. */
void secure_clear(std::string& secret) noexcept {
    for (volatile char& c : secret)
        c = '\0';
    secret.clear();
}

/* Production credential source: the operator's terminal. Prompts go to stderr — the operator's channel, same as the
   QR fallback — and the answer goes only to TDLib, never to the log. */
std::optional<std::string> console_auth_input(AuthCredential kind, std::stop_token stop) {
    const bool password = kind == AuthCredential::password;
    std::cerr << (password ? "[AUTH] Enter 2FA password: " : "[AUTH] Enter SMS/Telegram code: ");
    std::optional<std::string> value;
    {
        const platform::ScopedEchoOff quiet(password);
        value = platform::read_console_line(stop);
    }
    if (value && password) std::cerr << '\n'; /* the un-echoed Enter leaves the prompt line open */
    return value;
}

} // namespace

/* ------------------------------------------------------------------ */
/* TgChannel                                                            */
/* ------------------------------------------------------------------ */

/* File-local on purpose: tests reach the channel through make_channel, never the class. */
namespace {

class TgChannel : public aw::smlq_sfw::core::channel::IChannel {
public:
    TgChannel(std::shared_ptr<aw::tobus::IEventBus> bus, aw::smlq_sfw::core::TelegramConfig config,
              std::shared_ptr<core::ITelemetry> telemetry, qr_renderer_fn qr_renderer, auth_input_fn auth_input,
              td_client_fn td_client_factory, steady_clock_fn clock, trace_id_fn trace_id,
              std::chrono::milliseconds shutdown_step_timeout)
        : bus_(std::move(bus)),
          telemetry_(std::move(telemetry)),
          config_(std::move(config)),
          qr_renderer_(std::move(qr_renderer)),
          auth_input_(std::move(auth_input)),
          td_client_factory_(std::move(td_client_factory)),
          shutdown_step_timeout_(shutdown_step_timeout),
          now_fn_(std::move(clock)),
          trace_id_fn_(std::move(trace_id)),
          outbound_bucket_(config_.outbound_rate, now()) {
        if (config_.husband_user_id != 0) {
            contact_user_ids_.insert(config_.husband_user_id);
        }
    }

    ~TgChannel() override {
        /* Ensure threads are stopped if stop() was not called. Subscriptions go first: a handler must never run
           against a member being destroyed, and the bus may deliver until the handle is gone. The loop then closes
           TDLib within its budgets as it would for stop(), without the lifecycle bookkeeping. */
        send_sub_.reset();
        typing_sub_.reset();
        accepting_ = false;
        closing_ = true;
        stop_prompt_thread();
        if (receive_thread_.joinable()) {
            tel::Debug("channel_tg: destructor joining receive_thread");
            receive_thread_.join();
        }
        if (client_) {
            tel::Warn("channel_tg: stop() was never called — TDLib client destroyed by the destructor");
            client_.reset();
        }
    }

    /* Single-shot: a channel starts once and is not restartable after stop(), because TDLib needs a fresh client for
       that. Repeated or concurrent calls are still safe: a repeated call is a logged no-op, and a stop() that arrives
       while start() is still building the client waits for it, so the channel never keeps running after stop()
       returned. */
    aw::tpl::threading::tasks::Task<void> start() override {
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
        } catch (...) {
            /* Nothing is running: back to idle, so a stop() never waits for a start that will not complete. */
            set_lifecycle(Lifecycle::idle);
            throw;
        }
        subscribe_to_commands();
        set_lifecycle(Lifecycle::running);
        co_return;
    }

    /* The composition root's first shutdown step. Inbound traffic ends here; outbound goes on, because the root
        stops the consumers next and drains the bus, and the commands that delivers must still reach TDLib. */
    void stop_accepting() override {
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

    /* The composition root's last shutdown step, called after it drained the bus: no command delivery is in flight,
        and the channel never drains a bus it does not own. What remains is the receive loop's, started by closing_:
        it settles the sends still pending, sends TDLib's close and keeps receiving until TDLib confirms it, each
        within shutdown_step_timeout_, and only then is the client destroyed here — never implicitly, never after
        the log is shut down. The join is bounded by those two budgets. */
    aw::tpl::threading::tasks::Task<void> stop() override {
        {
            std::unique_lock lock(lifecycle_mutex_);
            /* A start() in flight owns the thread handle until it returns; a stop() in flight does the teardown. */
            lifecycle_cv_.wait(
                lock, [this]() { return lifecycle_ != Lifecycle::starting && lifecycle_ != Lifecycle::stopping; });
            if (lifecycle_ == Lifecycle::stopped) {
                tel::Warn("channel_tg: stop() ignored — channel is already stopped");
                co_return;
            }
            lifecycle_ = Lifecycle::stopping;
        }

        tel::Info("channel_tg: stopping");
        /* From here on TDLib closing is on purpose: report_terminal() stays silent. */
        accepting_ = false;

        /* First, so no new delivery enters send() while the client is being torn down. */
        send_sub_.reset();
        typing_sub_.reset();

        /* Before closing_, so a prompt still waiting for the operator cannot send a code after the close. */
        stop_prompt_thread();

        closing_ = true;
        if (receive_thread_.joinable()) {
            tel::Debug("channel_tg: joining receive_thread");
            receive_thread_.join();
        }
        if (client_) {
            tel::Info("channel_tg: TDLib client destroyed");
            client_.reset();
        }
        set_lifecycle(Lifecycle::stopped);
        /* Nothing more can arrive or be sent: an orderly fact for consumers, distinct from ChannelErrorEvent. */
        bus_->publish(core::channel::ChannelStoppedEvent{});
        tel::Info("channel_tg: stopped");
        co_return;
    }

    /* Outbound half of the bus contract; reached only through the subscriptions start() registers. The command is
       validated before anything else — its validity does not depend on the channel's state — and Telegram's text
       limit is applied here, the one place that knows it: a longer text goes out as consecutive messages, the first
       of them the reply. Each part is a normal sendMessage and draws on the chat's quota like any message, so the
       limiter drops a part beyond the burst with its usual Warn instead of queuing it.
       ponytail: no send is queued, so a third part inside the chat's burst window is lost — the echo is at most two
       parts and the LLM schema caps a reply at the limit; a queued send is the upgrade path if a feature needs more. */
    void send(core::channel::OutgoingMessage message, TraceId trace_id) {
        if (message.text.empty()) {
            reject_send(message, trace_id, "empty text");
            return;
        }
        if (!message.attachments.empty()) {
            reject_send(message, trace_id,
                        fmt::format("{} attachment(s) — this build sends text only", message.attachments.size()));
            return;
        }
        if (!is_authorized_) {
            reject_unauthorized("send", trace_id, message.chat_id);
            telemetry_->message_sent(core::SendStatus::dropped);
            return;
        }

        const auto parts = split_message_text(message.text);
        if (parts.size() > 1) {
            tel::Debug("channel_tg: text over Telegram's limit — sending in {} parts chat_id={} trace_id={}",
                       parts.size(), message.chat_id, trace_id);
        }
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const auto& part = parts.at(i);
            tel::Debug("channel_tg: sending text chat_id={} trace_id={} len={}", message.chat_id, trace_id,
                       part.size());

            auto content = td_api::make_object<td_api::inputMessageText>();
            content->text_ = td_api::make_object<td_api::formattedText>();
            content->text_->text_ = part;

            auto msg = td_api::make_object<td_api::sendMessage>();
            msg->chat_id_ = message.chat_id;
            msg->input_message_content_ = std::move(content);

            /* Only the first part is the reply; the rest follow as plain messages of the chat. */
            if (i == 0 && message.reply_to_message_id) {
                auto reply_obj = td_api::make_object<td_api::inputMessageReplyToMessage>();
                reply_obj->message_id_ = *message.reply_to_message_id;
                msg->reply_to_ = std::move(reply_obj);
            }

            send_request(RequestKind::send_message, trace_id, message.chat_id, std::move(msg));
        }
    }

    void send_typing(ChatId chat_id, TraceId trace_id) {
        if (!is_authorized_) {
            reject_unauthorized("send_typing", trace_id, chat_id);
            return;
        }

        tel::Trace("channel_tg: send_typing chat_id={} trace_id={}", chat_id, trace_id);

        auto action = td_api::make_object<td_api::sendChatAction>();
        action->chat_id_ = chat_id;
        action->action_ = td_api::make_object<td_api::chatActionTyping>();
        send_request(RequestKind::typing, trace_id, chat_id, std::move(action));
    }

private:
    /* ----- lifecycle ----- */

    /* The channel is a full bus participant: it consumes the commands other domains publish instead of exposing
       a send method, so outbound traffic has exactly one path and the composition root holds no channel pointer
       it could call. Registered after open() so a command can never reach a client that does not exist. */
    void subscribe_to_commands() {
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

    /* idle → starting → running → quiescing → stopping → stopped. quiescing is stop_accepting(): inbound traffic
        has ended, commands still run; stop() accepts running or quiescing alike. */
    enum class Lifecycle : std::uint8_t { idle, starting, running, quiescing, stopping, stopped };

    static constexpr std::string_view name(Lifecycle s) noexcept {
        switch (s) {
        case Lifecycle::idle:
            return "idle";
        case Lifecycle::starting:
            return "starting";
        case Lifecycle::running:
            return "running";
        case Lifecycle::quiescing:
            return "quiescing";
        case Lifecycle::stopping:
            return "stopping";
        case Lifecycle::stopped:
            return "stopped";
        }
        return "unknown";
    }

    void set_lifecycle(Lifecycle s) {
        {
            std::scoped_lock lock(lifecycle_mutex_);
            lifecycle_ = s;
        }
        lifecycle_cv_.notify_all();
    }

    /* Runs with lifecycle_ == starting. Anything here may throw: nothing is left running behind, the thread being
       the last thing created. */
    void open() {
        is_running_ = true;
        /* Armed before the first update: a TDLib that never reports a connection state is as unreachable as one
           that reports `connecting` forever. */
        connect_deadline_at_ = now() + std::chrono::seconds(config_.connect_timeout_sec);
        connect_windows_spent_ = 0;
        telemetry_->set_connection_state(core::ConnectionState::connecting);

        tel::Info("channel_tg: starting, db={}", config_.tdlib_db_path);

        /* The directory holds the account's authorisation key, so it is the owner's alone — create_directories by
         * itself would leave it at the umask's 0755. Failure is reported through the error code (a path below a
         * regular file, a read-only parent): check it, or the start would continue and fail later inside TDLib
         * with a message that names neither the path nor the cause. Anything here may throw; app maps it to
         * exit 3. */
        auto dir = platform::ensure_private_directory(config_.tdlib_db_path);
        if (!dir) {
            constexpr core::ErrorCode kCode = core::ErrorCode::storage_unavailable;
            tel::Critical("channel_tg: cannot prepare tdlib db directory '{}' [{}]: {}", config_.tdlib_db_path,
                          core::Error{kCode, ""}.code_name(), dir.error().message());
            throw std::runtime_error(fmt::format("tdlib db directory '{}' cannot be prepared: {}",
                                                 config_.tdlib_db_path, dir.error().message()));
        }
        if (dir->tightened) {
            tel::Warn("channel_tg: tdlib db directory '{}' was accessible by group or others — restricted to 0700",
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
            db_key_ = std::move(*key);
            tel::Info("channel_tg: tdlib session database encrypted ({}-byte key)", db_key_.size());
        }

        if (!client_) client_ = td_client_factory_();

        setup_proxy();

        /* Kickstart TDLib auth flow — without an initial request, no updates arrive */
        send_tracked_request(RequestKind::authorization_state, {}, 0,
                             td_api::make_object<td_api::getAuthorizationState>());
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
                /* Last thing in the iteration, and outside the boundary on purpose: everything received has been
                applied to the pending sends and the auth state before the shutdown decides on them, and whatever the
                iteration did — threw included — the shutdown must progress, or stop() would join a loop that never
                exits. */
                shutdown_step();
            }
            tel::Debug("channel_tg: receive_loop exited");
            /* A dead receive loop can no longer serve the session, whatever TDLib last reported. */
            mark_authorized(false);
        });
    }

    /* One iteration of the receive loop, without its exception boundary and without shutdown_step(): the
       housekeeping checks, then one receive and the dispatch of what it brought. Reports the id of the response being
       handled so that a failure can name it. Receive thread only. */
    void receive_one(std::uint64_t& req_id, std::int32_t& object_id) {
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

        /* receive() blocks up to 0.1s — keeps the loop responsive without spin */
        auto response = client_->receive(0.1);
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

    /* The catch side of the boundary: one failure is logged and forgiven, the loop goes on. Reaching
       telegram.receive_failure_limit in a row — a bus that refuses every event, memory that will not allocate — means
       nothing the loop does succeeds, so the streak ends as a terminal ChannelErrorEvent, like a session TDLib closed;
       the root then stops the channel, and a failure past the limit is logged like the first. A bus that refuses that
       event too is the one failure the boundary leaves alone: nothing else could tell the process to stop, and the
       Critical line is flushed before the publish. */
    void iteration_failed(std::uint64_t req_id, std::int32_t object_id, std::string_view what) {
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

    /* Sends whose outcome TDLib has not reported yet: sendMessage requests still to be answered, plus the provisional
       messages waiting for updateMessageSendSucceeded / Failed. Receive thread only. */
    [[nodiscard]] std::size_t pending_sends() {
        std::scoped_lock lock(requests_mutex_);
        const auto unanswered = std::ranges::count_if(
            requests_, [](const auto& entry) { return entry.second.kind == RequestKind::send_message; });
        return static_cast<std::size_t>(unanswered) + inflight_sends_.size();
    }

    /* The tail of stop(), run by the thread that alone knows which sends are pending — stop() only sets closing_
       and joins. Two bounded steps on the injected clock, each within shutdown_step_timeout_: wait for the pending
       sends to settle, then send close and keep receiving until TDLib reports authorizationStateClosed. A step that
       runs out of time logs at Error and the shutdown goes on; the loop's exit is what stop() joins. Receive thread
       only, once per iteration. */
    void shutdown_step() {
        if (!closing_ || !is_running_) return;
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
    }

    /* What a request to TDLib is for. Every request is remembered by query id under this, with the chat and trace it
        belongs to, so its answer is attributed to what was asked — never guessed from the type of what came back,
        which would hand the first future call that also answers `user` or `users` the own id or the allowlist. */
    enum class RequestKind : std::uint8_t {
        authorization_state, /* getAuthorizationState: the kickstart */
        parameters,          /* setTdlibParameters */
        qr_code,             /* requestQrCodeAuthentication */
        phone_number,        /* setAuthenticationPhoneNumber, when telegram.phone is set */
        code,                /* checkAuthenticationCode */
        password,            /* checkAuthenticationPassword */
        me,                  /* getMe */
        contacts,            /* getContacts */
        send_message,        /* sendMessage */
        typing,              /* sendChatAction */
        view_messages,       /* viewMessages */
        proxy_add,           /* addProxy, enabled */
        proxy_disable,       /* disableProxy: no proxy is configured */
        close,               /* close: the end of stop(), answered by authorizationStateClosed */
    };

    struct PendingRequest {
        RequestKind kind;
        TraceId trace_id;
        ChatId chat_id = 0;
    };

    static constexpr std::string_view name(RequestKind r) noexcept {
        switch (r) {
        case RequestKind::authorization_state:
            return "getAuthorizationState";
        case RequestKind::parameters:
            return "setTdlibParameters";
        case RequestKind::qr_code:
            return "requestQrCodeAuthentication";
        case RequestKind::phone_number:
            return "setAuthenticationPhoneNumber";
        case RequestKind::code:
            return "checkAuthenticationCode";
        case RequestKind::password:
            return "checkAuthenticationPassword";
        case RequestKind::me:
            return "getMe";
        case RequestKind::contacts:
            return "getContacts";
        case RequestKind::send_message:
            return "sendMessage";
        case RequestKind::typing:
            return "sendChatAction";
        case RequestKind::view_messages:
            return "viewMessages";
        case RequestKind::proxy_add:
            return "addProxy";
        case RequestKind::proxy_disable:
            return "disableProxy";
        case RequestKind::close:
            return "close";
        }
        return "unknown";
    }

    /* The login requests: TDLib answers a refused credential with an error and stays in the state, which only a new
        prompt can fix; everything else needs the operator. */
    static constexpr bool is_login(RequestKind r) noexcept {
        return r == RequestKind::parameters || r == RequestKind::qr_code || r == RequestKind::phone_number ||
               r == RequestKind::code || r == RequestKind::password;
    }

    /* What the operator types in for a login request; the QR code, the parameters and the phone number are not entered. */
    static constexpr std::optional<AuthCredential> credential(RequestKind r) noexcept {
        switch (r) {
        case RequestKind::code:
            return AuthCredential::code;
        case RequestKind::password:
            return AuthCredential::password;
        default:
            return std::nullopt;
        }
    }

    /* The core code a rejected request is reported under: a failed lookup of the session or the contacts is a
        connection problem, a refused outbound call a send failure (login requests go through handle_auth_error). A
        flood wait is named as such whatever the request was. */
    static constexpr core::ErrorCode error_code(RequestKind r) noexcept {
        switch (r) {
        case RequestKind::authorization_state:
        case RequestKind::contacts:
            return core::ErrorCode::channel_connection_fail;
        case RequestKind::me:
        case RequestKind::send_message:
        case RequestKind::typing:
        case RequestKind::view_messages:
            return core::ErrorCode::channel_send_fail;
        case RequestKind::proxy_add:
        case RequestKind::proxy_disable:
            return core::ErrorCode::config_invalid;
        case RequestKind::close:
            return core::ErrorCode::channel_connection_fail;
        case RequestKind::parameters:
        case RequestKind::qr_code:
        case RequestKind::phone_number:
        case RequestKind::code:
        case RequestKind::password:
            return core::ErrorCode::channel_auth_fail;
        }
        return core::ErrorCode::channel_send_fail;
    }

    /* A command that cannot be sent as asked is rejected whole, never sent in part: the text without its media
       would be an execution the publisher could not see. One Error line with the trace and the stable code, and
       counted like every other outbound drop. */
    void reject_send(const core::channel::OutgoingMessage& message, const TraceId& trace_id, std::string reason) {
        const core::Error err(core::ErrorCode::channel_send_fail, std::move(reason), trace_id);
        tel::Error("channel_tg: sendMessage rejected trace_id={} chat_id={} error_code={} ({}) — {}", err.trace_id,
                   message.chat_id, static_cast<int>(err.code), err.code_name(), err.message);
        telemetry_->message_sent(core::SendStatus::dropped);
    }

    /* A command that reached a channel not yet authorised cannot be executed and is not retried: the publisher is
        told through the log, with the code that distinguishes "not logged in yet" from a refused send. Typing is
        the same failure for the same reason, which is why both paths share this line; the caller counts what the
        metric means — a dropped message, not a dropped indicator. */
    static void reject_unauthorized(std::string_view what, const TraceId& trace_id, ChatId chat_id) {
        const core::Error err(core::ErrorCode::channel_auth_fail, "not authorized", trace_id);
        tel::Error("channel_tg: {} rejected trace_id={} chat_id={} error_code={} ({}) — {}", what, err.trace_id,
                   chat_id, static_cast<int>(err.code), err.code_name(), err.message);
    }

    /* Outbound path for user-driven traffic (send, typing, read receipts). sendMessage draws on its chat's quota
        as well as the global ceiling. Drops are fire-and-forget by design, never silent: the trace and the stable
        code are logged. */
    template <typename Function>
    void send_request(RequestKind kind, const TraceId& trace_id, ChatId chat_id, td_api::object_ptr<Function> request) {
        const auto refusal = allow_outbound(kind == RequestKind::send_message ? std::optional{chat_id} : std::nullopt);
        if (refusal) {
            log_rate_limited(name(kind), trace_id, chat_id, *refusal);
            if (kind == RequestKind::send_message) telemetry_->message_sent(core::SendStatus::dropped);
            return;
        }
        send_tracked_request(kind, trace_id, chat_id, std::move(request));
    }

    /* Every caller runs after start(); a missing client is a lifecycle bug, and login must not sit on a request
        that was never sent. The trace travels with the request so the dropped command can be found in the log. */
    [[nodiscard]] bool have_client(std::int32_t function_id, const TraceId& trace_id) const {
        if (client_) return true;
        const core::Error err(
            core::ErrorCode::channel_send_fail,
            fmt::format("request dropped — client not started (programming error) function_id={}", function_id),
            trace_id);
        tel::Error("channel_tg: request rejected trace_id={} error_code={} ({}) — {}", err.trace_id,
                   static_cast<int>(err.code), err.code_name(), err.message);
        return false;
    }

    /* Every request goes through here and is registered before it is sent: the receive thread must never see a
        response to a request it cannot look up yet. Bounded — the oldest entry is forgotten once the cap is hit — so
        a TDLib that stops answering cannot grow the table without end; the forgotten entry's answer is then logged
        as untracked. */
    template <typename Function>
    void send_tracked_request(RequestKind kind, const TraceId& trace_id, ChatId chat_id,
                              td_api::object_ptr<Function> request) {
        if (!have_client(Function::ID, trace_id)) return;
        const auto id = next_query_id_++;
        std::uint64_t forgotten = 0;
        {
            std::scoped_lock lock(requests_mutex_);
            if (requests_.size() >= kMaxPendingRequests) {
                forgotten = requests_.begin()->first;
                requests_.erase(requests_.begin());
            }
            requests_.emplace(id, PendingRequest{kind, trace_id, chat_id});
        }
        if (forgotten) {
            tel::Warn("channel_tg: {} requests in flight — req={} is forgotten and its answer will be untracked",
                      kMaxPendingRequests, forgotten);
        }
        client_->send(id, std::move(request));
    }

    /* Forgets the entry, so a repeated or stale id is just any other untracked response. */
    [[nodiscard]] std::optional<PendingRequest> take_request(std::uint64_t req_id) {
        std::scoped_lock lock(requests_mutex_);
        const auto it = requests_.find(req_id);
        if (it == requests_.end()) return std::nullopt;
        auto request = it->second;
        requests_.erase(it);
        return request;
    }

    [[nodiscard]] SteadyClock::time_point now() const { return now_fn_ ? now_fn_() : SteadyClock::now(); }

    /* Telegram's clock, as TDLib reports it: updateOption("unix_time") carries an optionValueInteger of the
       server time in whole seconds — TDLib's own estimate, the local clock plus the offset it measured against the
       server, re-sent whenever that offset moves by more than half a second (NTP step, resume from suspend).
       Every message's date_ is cut from the same clock, so the two compare without the host's wall clock in
       between: a host that runs minutes ahead or behind no longer drops fresh messages as backlog or answers the
       backlog as fresh. Receive thread only. */
    std::optional<std::int64_t> server_unix_time_;

    /* Backlog boundary in server seconds: the unix_time TDLib last reported when the session became ready — after
       any-length QR login, so the login's own backlog lies behind it. A message dated more than
       kBacklogToleranceSec before it is backlog: acknowledged, never answered (PROJECT_CONTEXT decision 6).
       The tolerance covers date_'s truncation to whole seconds — a message sent within the start-up second carries
       the boundary itself and passes under `<` — and nothing wider, because wider slack would answer the last
       seconds of the backlog. */
    static constexpr std::int64_t kBacklogToleranceSec = 0;
    std::optional<std::int64_t> backlog_boundary_;

    /* Why the limiter refused a request, and for how long: the gate is named in the log so a drop is attributable. */
    struct Refusal {
        std::string_view gate;
        std::chrono::milliseconds wait;
    };

    /* Time left on a flood-wait deadline; none once it has passed. */
    [[nodiscard]] static std::optional<std::chrono::milliseconds>
    time_left(const std::optional<SteadyClock::time_point>& until, SteadyClock::time_point t) {
        if (!until || t >= *until) return std::nullopt;
        return std::chrono::duration_cast<std::chrono::milliseconds>(*until - t);
    }

    /* The limiter for one throttled request. The account-wide flood pause refuses first and costs no token;
        sendMessage then draws on its chat's quota before the global ceiling, so a chat over its own quota costs
        the shared bucket nothing and one chatty chat cannot starve the others. */
    [[nodiscard]] std::optional<Refusal> allow_outbound(std::optional<ChatId> chat_id) {
        std::scoped_lock lock(limit_mutex_);
        const auto t = now();
        if (const auto left = time_left(flood_until_, t)) return Refusal{"flood-wait cooldown", *left};
        if (chat_id) {
            if (const auto wait = chat_limit(*chat_id, t).try_acquire(t)) return Refusal{"chat quota", *wait};
        }
        if (const auto wait = outbound_bucket_.try_acquire(t)) return Refusal{"global ceiling", *wait};
        return std::nullopt;
    }

    /* The chat's sendMessage quota, full on first use. Bounded like the request table: past the cap the first row
        is forgotten and that chat starts over with a full bucket. */
    [[nodiscard]] TokenBucket& chat_limit(ChatId chat_id, SteadyClock::time_point t) {
        const auto it = chat_buckets_.find(chat_id);
        if (it != chat_buckets_.end()) return it->second;
        if (chat_buckets_.size() >= kMaxChatBuckets) chat_buckets_.erase(chat_buckets_.begin());
        return chat_buckets_.emplace(chat_id, TokenBucket(config_.message_rate, t)).first->second;
    }

    /* A limiter drop is never silent: the request, its trace, the chat and the stable code are in one Warn line. */
    static void log_rate_limited(std::string_view what, const TraceId& trace_id, ChatId chat_id,
                                 const Refusal& refusal) {
        const core::Error err(core::ErrorCode::channel_rate_limit, "", trace_id);
        tel::Warn("channel_tg: {} dropped trace_id={} chat_id={} error_code={} ({}) — {} ({}ms left)", what,
                  err.trace_id, chat_id, static_cast<int>(err.code), err.code_name(), refusal.gate,
                  refusal.wait.count());
    }

    /* Per-sender inbound limiter. Called only for senders that already passed the allowlist,
       so the bucket map is bounded by the contact count. */
    bool allow_sender(UserId sender_uid) {
        std::scoped_lock lock(limit_mutex_);
        const auto t = now();
        auto iter = sender_buckets_.find(sender_uid);
        if (iter == sender_buckets_.end()) {
            const bool is_husband = config_.husband_user_id != 0 && sender_uid == config_.husband_user_id;
            iter = sender_buckets_
                       .emplace(sender_uid, TokenBucket(is_husband ? config_.husband_rate : config_.contact_rate, t))
                       .first;
        }
        if (const auto wait = iter->second.try_acquire(t)) {
            tel::Warn("channel_tg: rate limit — dropped message sender_uid={} cooldown={}ms", sender_uid,
                      wait->count());
            return false;
        }
        return true;
    }

    /* ----- auth helpers ----- */

    /* The config link is the single source of truth for the proxy. TDLib remembers the enabled proxy in its session
       directory, so an empty link actively disables whatever an earlier one left behind — a removed proxy must not
       outlive the setting. TDLib answers both before authorization. */
    void setup_proxy() {
        if (config_.proxy.empty()) {
            tel::Debug("channel_tg: no proxy configured — disabling any TDLib remembered");
            send_tracked_request(RequestKind::proxy_disable, {}, 0, td_api::make_object<td_api::disableProxy>());
            return;
        }
        /* Unreachable after core's validation; fail closed like any other start failure. */
        auto proxy = core::parse_proxy_link(config_.proxy);
        if (!proxy) {
            tel::Critical("channel_tg: telegram.proxy is not a valid link: {}", proxy.error());
            throw std::runtime_error(proxy.error());
        }
        /* The label is what the log may show: never the secret or the credentials. */
        proxy_label_ = fmt::format("{}:{} ({})", proxy->server, proxy->port,
                                   proxy->kind == core::ProxyConfig::Kind::mtproto ? "mtproto" : "socks5");
        tel::Info("channel_tg: enabling proxy {}", proxy_label_);
        auto request = td_api::make_object<td_api::addProxy>();
        request->proxy_ = make_td_proxy(*proxy);
        request->enable_ = true;
        send_tracked_request(RequestKind::proxy_add, {}, 0, std::move(request));
    }

    /* Whom the operator should look at when the socket never reaches ready: the network, or the proxy the traffic
       goes through. */
    [[nodiscard]] std::string unreachable_hint() const {
        if (proxy_label_.empty()) {
            return "the network is the suspect (blocked? DNS?). Use a VPN or a proxy and restart";
        }
        return fmt::format("the proxy {} is the suspect (running? reachable from here? link still valid?) — fix "
                           "telegram.proxy and restart",
                           proxy_label_);
    }

    void send_params() {
        tel::Debug("channel_tg: auth — sending TDLib parameters");
        auto p = td_api::make_object<td_api::setTdlibParameters>();
        p->use_test_dc_ = false;
        p->database_directory_ = config_.tdlib_db_path;
        /* Empty means TDLib's own default key; whatever is here was decoded in open(). */
        p->database_encryption_key_ = db_key_;
        p->use_file_database_ = false;
        p->use_chat_info_database_ = false;
        p->use_message_database_ = true;
        p->use_secret_chats_ = false;
        p->api_id_ = config_.api_id;
        p->api_hash_ = config_.api_hash;
        p->system_language_code_ = "en";
        p->device_model_ = "Desktop";
        /* What Telegram's session list shows for this login: the release the binary was built from. */
        p->application_version_ = std::string(build::kVersion);
        send_tracked_request(RequestKind::parameters, {}, 0, std::move(p));
    }

    /* ----- authorization state machine ----- */

    /* A state this build cannot satisfy is a dead end — TDLib sends nothing more until it is answered — so the
       session fails once, naming what the operator has to do. */
    void reject_auth_state(std::string_view state, std::string action) {
        const core::Error err(core::ErrorCode::channel_auth_fail,
                              fmt::format("cannot handle authorization state {}: {}", state, action));
        tel::Error("channel_tg: auth — error_code={} ({}) — {}", static_cast<int>(err.code), err.code_name(),
                   err.message);
        mark_authorized(false);
        report_terminal(err.code, err.message);
    }

    void handle_auth_state(td_api::object_ptr<td_api::AuthorizationState> state) {
        if (!state) return;
        /* A new state means TDLib moved on or asked afresh: the rejection count starts over. */
        auth_failures_ = 0;

        switch (state->get_id()) {
        case td_api::authorizationStateWaitTdlibParameters::ID:
            tel::Info("channel_tg: auth — wait_tdlib_parameters");
            send_params();
            break;

        case td_api::authorizationStateWaitPhoneNumber::ID: {
            /* The login is chosen in config.json, not by what goes wrong at runtime: a set telegram.phone logs in by
               the code Telegram sends to it, an empty one by QR. There is no fallback from one to the other — a
               rejected number is terminal, naming the setting, instead of a QR printed where nobody can scan it. The
               number is a secret for the log like api_hash: the line says which login this is, never to whom. */
            if (config_.phone.empty()) {
                tel::Info("channel_tg: auth — wait_phone_number, requesting QR (telegram.phone is not set)");
                send_tracked_request(RequestKind::qr_code, {}, 0,
                                     td_api::make_object<td_api::requestQrCodeAuthentication>());
                break;
            }
            tel::Info(
                "channel_tg: auth — wait_phone_number, logging in with telegram.phone; Telegram sends the code to "
                "the account's apps or by SMS");
            /* Flash calls, missed calls and the Android SMS retriever need the phone in hand; the number is the
               operator's, not this machine's. Defaults say exactly that. */
            auto settings = td_api::make_object<td_api::phoneNumberAuthenticationSettings>();
            send_tracked_request(
                RequestKind::phone_number, {}, 0,
                td_api::make_object<td_api::setAuthenticationPhoneNumber>(config_.phone, std::move(settings)));
            break;
        }

        case td_api::authorizationStateWaitOtherDeviceConfirmation::ID: {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            auto& s = static_cast<td_api::authorizationStateWaitOtherDeviceConfirmation&>(*state);
            /* The link arrives from the network: anything but a well-formed tg://login URL stops here,
               before it can reach the renderer or the log. Nobody can scan such a link, so waiting would be a
               hang: the operator restarts for a fresh one. */
            if (!is_valid_tg_login_link(s.link_)) {
                reject_auth_state("wait_other_device_confirmation",
                                  fmt::format("TDLib produced a malformed QR login link (expected "
                                              "tg://login?token=<base64url>, got len={}, content withheld); restart "
                                              "the service to request a new one",
                                              s.link_.size()));
                break;
            }
            /* The link is a bearer credential: whoever opens it first is the account this client is authorized as.
               It goes to the operator's terminal only — never to tel::*, which persists it in the log file and in
               log shipping. */
            tel::Info("channel_tg: auth — QR ready, link printed to the terminal; scan it with Telegram (Settings → "
                      "Devices → Link Desktop Device)");
            if (const int rc = qr_renderer_(s.link_); rc != 0) {
                tel::Warn("channel_tg: auth — QR renderer failed rc={}, link printed as fallback", rc);
            }
            break;
        }

        case td_api::authorizationStateWaitCode::ID:
            tel::Info("channel_tg: auth — wait_code");
            request_prompt(AuthCredential::code);
            break;

        case td_api::authorizationStateWaitPassword::ID:
            tel::Info("channel_tg: auth — wait_password (2FA)");
            request_prompt(AuthCredential::password);
            break;

        case td_api::authorizationStateReady::ID:
            tel::Info("channel_tg: auth — ready, fetching own user id");
            /* The backlog boundary is cut now, not at start(): the QR login can take minutes and whatever
               arrived during it is backlog. TDLib sends unix_time with its first updates and again whenever its
               server offset moves, so a session that reached ready without one came from a TDLib this build
               cannot date messages against; fail closed rather than answer an undatable backlog. */
            if (!server_unix_time_) {
                report_terminal(core::ErrorCode::channel_connection_fail,
                                "TDLib reported no unix_time option before the session became ready");
                return;
            }
            backlog_boundary_ = server_unix_time_;
            tel::Debug("channel_tg: backlog boundary set to server time {} (tolerance {}s)", *backlog_boundary_,
                       kBacklogToleranceSec);
            mark_authorized(true);
            send_tracked_request(RequestKind::me, {}, 0, td_api::make_object<td_api::getMe>());
            load_contacts();
            break;

        case td_api::authorizationStateLoggingOut::ID:
            tel::Warn("channel_tg: auth — logging out");
            mark_authorized(false);
            report_terminal(core::ErrorCode::channel_auth_fail, "Telegram session logged out");
            break;

        case td_api::authorizationStateClosing::ID:
            tel::Warn("channel_tg: auth — closing");
            break;

        case td_api::authorizationStateClosed::ID:
            tel::Info("channel_tg: auth — closed, stopping receive loop");
            mark_authorized(false);
            is_running_ = false;
            report_terminal(core::ErrorCode::channel_connection_fail, "TDLib client closed");
            break;

        case td_api::authorizationStateWaitEmailAddress::ID:
        case td_api::authorizationStateWaitEmailCode::ID:
            /* Sign-in by e-mail code: there is no prompt for it, and the QR flow does not pass through here. */
            reject_auth_state("wait_email_address/wait_email_code",
                              "the account signs in with an e-mail code, which this build cannot enter; sign in from "
                              "a Telegram app, then link this device with its QR code (Settings → Devices → Link "
                              "Desktop Device)");
            break;

        case td_api::authorizationStateWaitRegistration::ID:
            reject_auth_state("wait_registration",
                              "the phone number is not registered yet; register the account in a Telegram app first, "
                              "then link this device with its QR code");
            break;

        default:
            reject_auth_state(fmt::format("id={}", state->get_id()),
                              "this build has no handler for it; link the device with a QR code from a signed-in "
                              "Telegram app (Settings → Devices → Link Desktop Device)");
            break;
        }
    }

    /* TDLib answers a rejected code or password with an error and stays in the same authorization state, so no new
       prompt would ever arrive: ask again, at most auth_max_attempts times in a row. Everything else needs the
       operator, and so does a limit that was reached: the session is dead and the supervisor's restart is the next
       attempt. */
    void handle_auth_error(RequestKind kind, const td_api::error& err) {
        core::Error failure(core::ErrorCode::channel_auth_fail,
                            fmt::format("{} rejected: tdlib code {} {}", name(kind), err.code_, err.message_));
        const auto prompt = credential(kind);
        bool again = false;
        if (prompt) {
            ++auth_failures_;
            again = is_retryable_auth_error(err) && auth_failures_ < config_.auth_max_attempts;
        }
        const auto attempts = prompt ? fmt::format(" attempt {}/{}:", auth_failures_, config_.auth_max_attempts) : ":";
        tel::Error("channel_tg: auth — error_code={} ({}){} {}{}", static_cast<int>(failure.code), failure.code_name(),
                   attempts, failure.message, again ? " — asking again" : "");
        if (again) {
            request_prompt(*prompt);
            return;
        }
        if (kind == RequestKind::parameters) {
            failure.message += parameters_remedy(err);
        } else if (kind == RequestKind::phone_number) {
            failure.message += " — check telegram.phone and restart the service";
        } else {
            failure.message += " — restart the service to log in again";
        }
        mark_authorized(false);
        report_terminal(failure.code, failure.message);
    }

    /* What the operator does about a rejected setTdlibParameters. A session made under another key — or under
       none, which in TDLib is a key too, one published in its source — cannot be opened and is never re-keyed:
       TdDb answers it with 401 "Wrong database encryption key", the only 401 on this path. */
    [[nodiscard]] std::string parameters_remedy(const td_api::error& err) const {
        if (err.code_ == 401) {
            return fmt::format(" — the session in '{}' was created with a different telegram.tdlib_db_key (or with "
                               "none): restore that key, or move the directory aside and start again to log in by QR",
                               config_.tdlib_db_path);
        }
        return " — check telegram.api_id, telegram.api_hash and that no other instance uses the session directory";
    }

    /* ----- credential prompts ----- */

    /* Called on the receive thread: it only hands the request over. The blocking provider call runs on
       prompt_thread_, so TDLib keeps being received while the operator thinks and stop() stays bounded. */
    void request_prompt(AuthCredential kind) {
        std::scoped_lock lock(prompt_mutex_);
        if (pending_prompt_) {
            tel::Warn("channel_tg: auth — prompt for {} already pending, dropping {} request",
                      credential_name(*pending_prompt_), credential_name(kind));
            return;
        }
        pending_prompt_ = kind;
        if (!prompt_thread_.joinable()) prompt_thread_ = std::thread([this]() { prompt_loop(); });
        prompt_cv_.notify_all();
    }

    static const char* credential_name(AuthCredential kind) noexcept {
        return kind == AuthCredential::code ? "login code" : "2FA password";
    }

    void prompt_loop() {
        tel::Debug("channel_tg: auth prompt thread started");
        std::unique_lock lock(prompt_mutex_);
        while (!prompt_stop_.stop_requested()) {
            prompt_cv_.wait(lock, [this]() { return prompt_stop_.stop_requested() || pending_prompt_.has_value(); });
            if (prompt_stop_.stop_requested()) break;
            /* The wait's predicate returns with a prompt pending or stop requested; the break above took the latter. */
            // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — guaranteed by the predicate, see above
            const auto kind = *pending_prompt_;
            pending_prompt_.reset();
            lock.unlock();
            run_prompt(kind);
            lock.lock();
        }
        tel::Debug("channel_tg: auth prompt thread exited");
    }

    /* Runs on the prompt thread, without prompt_mutex_ held. The credential itself is never logged. */
    void run_prompt(AuthCredential kind) {
        const char* what = credential_name(kind);
        std::optional<std::string> value;
        try {
            value = auth_input_(kind, prompt_stop_.get_token());
        } catch (const std::exception& e) {
            tel::Error("channel_tg: auth input for {} threw: {}", what, e.what());
        }
        const bool stopping = prompt_stop_.stop_requested();
        if (!stopping && value && !value->empty()) {
            tel::Info("channel_tg: auth — {} submitted", what);
            if (kind == AuthCredential::code) {
                send_tracked_request(RequestKind::code, {}, 0,
                                     td_api::make_object<td_api::checkAuthenticationCode>(*value));
            } else {
                send_tracked_request(RequestKind::password, {}, 0,
                                     td_api::make_object<td_api::checkAuthenticationPassword>(*value));
            }
        } else if (!stopping) {
            /* Without a credential the session can never become ready: fail closed so the supervisor and the health
               check see a dead process instead of a silent "authorized=0" that never changes. */
            const core::Error err(
                core::ErrorCode::channel_auth_fail,
                fmt::format("no {} entered (no console, EOF or empty input) — complete the first login "
                            "interactively, see README 'First-time login'",
                            what));
            tel::Error("channel_tg: auth — input unavailable error_code={} ({})", static_cast<int>(err.code),
                       err.code_name());
            mark_authorized(false);
            report_terminal(err.code, err.message);
        }
        if (value) secure_clear(*value);
    }

    /* Idempotent. prompt_mutex_ must be released before join(): the loop has to re-acquire it to observe the stop. */
    void stop_prompt_thread() {
        std::unique_lock lock(prompt_mutex_);
        prompt_stop_.request_stop();
        prompt_cv_.notify_all();
        const bool joinable = prompt_thread_.joinable();
        lock.unlock();
        if (joinable) prompt_thread_.join();
    }

    /* ----- message filter ----- */

    [[nodiscard]] bool accept_message(const td_api::message& msg) const {
        /* Drop outgoing and self-sent */
        if (msg.is_outgoing_) {
            tel::Trace("channel_tg: filter drop — is_outgoing chat={} msg={}", msg.chat_id_, msg.id_);
            return false;
        }

        /* Drop messages sent by our own account from another TDLib session or device */
        if (self_user_id_ != 0 && msg.sender_id_ && msg.sender_id_->get_id() == td_api::messageSenderUser::ID) {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            const auto sender_uid = static_cast<const td_api::messageSenderUser&>(*msg.sender_id_).user_id_;
            if (sender_uid == self_user_id_) {
                tel::Trace("channel_tg: filter drop — self-sent chat={} msg={}", msg.chat_id_, msg.id_);
                return false;
            }
        }

        /* A chat is what TDLib said it is in updateNewChat, which it guarantees to send before the chat id appears
           in any message; a chat it has not named is dropped, never guessed at from the id. Only a private chat
           is answered: a reply in a group or a channel is a broadcast, and a secret chat is not Alpha 1's scope. */
        const auto chat_type = chat_types_.find(msg.chat_id_);
        if (chat_type == chat_types_.end()) {
            tel::Debug("channel_tg: filter drop — chat type not known yet chat={} msg={}", msg.chat_id_, msg.id_);
            return false;
        }
        if (chat_type->second != td_api::chatTypePrivate::ID) {
            tel::Debug("channel_tg: filter drop — not a private chat chat={} msg={} chat_type={}", msg.chat_id_,
                       msg.id_, chat_type_name(chat_type->second));
            return false;
        }

        /* Default-deny: only a user sender that is the husband or a loaded contact passes.
           The husband is in the set from construction, so the filter is never open while contacts load. */
        if (!msg.sender_id_ || msg.sender_id_->get_id() != td_api::messageSenderUser::ID) {
            tel::Debug("channel_tg: filter drop — non-user sender chat={} msg={}", msg.chat_id_, msg.id_);
            return false;
        }
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto sender_uid = static_cast<const td_api::messageSenderUser&>(*msg.sender_id_).user_id_;
        /* A bot or a deleted account is never answered, allowlist or not: a bot that is a contact would answer
           every reply with a message of its own, and the loop would never end. Like the chat, a sender TDLib has
           not named in updateUser is dropped rather than assumed to be a person — the same guarantee covers it. */
        const auto sender_type = user_types_.find(sender_uid);
        if (sender_type == user_types_.end()) {
            tel::Debug("channel_tg: filter drop — sender type not known yet chat={} msg={} sender={}", msg.chat_id_,
                       msg.id_, sender_uid);
            return false;
        }
        if (sender_type->second != td_api::userTypeRegular::ID) {
            tel::Debug("channel_tg: filter drop — sender is not a regular user chat={} msg={} sender={} user_type={}",
                       msg.chat_id_, msg.id_, sender_uid, user_type_name(sender_type->second));
            return false;
        }
        if (!contact_user_ids_.contains(sender_uid)) {
            tel::Debug("channel_tg: filter drop — sender not allowed chat={} sender={} contacts_loaded={}",
                       msg.chat_id_, sender_uid, contacts_loaded_.load());
            return false;
        }

        /* Drop service messages (no messageText content) */
        if (!msg.content_ || msg.content_->get_id() != td_api::messageText::ID) {
            tel::Trace("channel_tg: filter drop — non-text content chat={} msg={}", msg.chat_id_, msg.id_);
            return false;
        }

        /* Startup backlog, in Telegram's own seconds (see backlog_boundary_). The boundary is cut when the session
           becomes ready; a message that arrives before that is backlog by definition — TDLib delivers none
           before ready, so this is the filter's own decision, not an error. */
        if (!backlog_boundary_) {
            tel::Debug("channel_tg: filter drop — backlog before the session was ready chat={} msg={}", msg.chat_id_,
                       msg.id_);
            return false;
        }
        const auto msg_time = static_cast<std::int64_t>(msg.date_);
        if (msg_time < *backlog_boundary_ - kBacklogToleranceSec) {
            tel::Debug("channel_tg: filter drop — backlog msg age={}s chat={} msg={}", *backlog_boundary_ - msg_time,
                       msg.chat_id_, msg.id_);
            return false;
        }

        /* Deduplication */
        if (is_duplicate(msg)) {
            tel::Trace("channel_tg: filter drop — duplicate chat={} msg={}", msg.chat_id_, msg.id_);
            return false;
        }

        return true;
    }

    /* A copy of a message published within kSeenTtl: TDLib can deliver one update through more than one path,
       and a duplicate must not be answered twice. A pure lookup — remembering is record_seen()'s, so this filter
       leaves no state behind that the next call would see. */
    [[nodiscard]] bool is_duplicate(const td_api::message& msg) const {
        const auto t = now();
        return std::ranges::any_of(seen_messages_, [&](const SeenMessage& seen) {
            return seen.chat_id == msg.chat_id_ && seen.message_id == msg.id_ && t < seen.expires_at;
        });
    }

    /* Remembered with the publish, not at the filter: the cache then holds exactly the messages that were
       answered, so a flood the limiter drops cannot push them out. Insertion order is steady-clock order, so
       the front is both the oldest and the first to expire; past the bound, or once expired, the front goes.
       Receive thread only. */
    void record_seen(const td_api::message& msg) {
        const auto t = now();
        seen_messages_.push_back({msg.chat_id_, msg.id_, t + kSeenTtl});
        while (seen_messages_.size() > kMaxSeenMessages || t >= seen_messages_.front().expires_at) {
            seen_messages_.pop_front();
        }
    }

    /* ----- update dispatcher ----- */

    void handle_update_impl(td_api::object_ptr<td_api::Object> update) {
        if (!update) return;

        switch (update->get_id()) {
        case td_api::updateAuthorizationState::ID: {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            auto& u = static_cast<td_api::updateAuthorizationState&>(*update);
            handle_auth_state(std::move(u.authorization_state_));
            break;
        }

        case td_api::updateNewMessage::ID: {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            auto& u = static_cast<td_api::updateNewMessage&>(*update);
            if (u.message_) {
                tel::Debug("channel_tg: updateNewMessage chat={} msg={} outgoing={}", u.message_->chat_id_,
                           u.message_->id_, u.message_->is_outgoing_);
                handle_new_message(std::move(u.message_));
            }
            break;
        }

        case td_api::updateConnectionState::ID: {
            /* The socket's state decides whether TDLib can deliver anything at all; without this line a
               session that is authorised but WaitingForNetwork looks identical to a working one. */
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            const auto& cs = static_cast<const td_api::updateConnectionState&>(*update);
            tel::Info("channel_tg: connection state={}", connection_state_name(*cs.state_));

            /* `ready` and `updating` both mean an established connection (updating = downloading the delta);
               messages flow in both. Anything else arms a deadline; reaching an established state cancels it.
               A state reported again while unchanged must not re-arm: a blocked TDLib re-sends `connecting`
               periodically, and a window that moved with every report would never close. */
            switch (cs.state_->get_id()) {
            case td_api::connectionStateReady::ID:
            case td_api::connectionStateUpdating::ID:
                telemetry_->set_connection_state(core::ConnectionState::ready);
                connect_deadline_at_ = {};
                /* Established: the link works, so a later drop starts with the full budget again. */
                connect_windows_spent_ = 0;
                break;
            case td_api::connectionStateWaitingForNetwork::ID:
                telemetry_->set_connection_state(core::ConnectionState::waiting);
                break;
            default:
                telemetry_->set_connection_state(core::ConnectionState::connecting);
                break;
            }
            if (connect_deadline_at_ == SteadyClock::time_point{} && !connection_is_established(cs.state_->get_id())) {
                arm_connect_deadline();
            }
            break;
        }

        case td_api::updateMessageSendSucceeded::ID: {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            const auto& u = static_cast<const td_api::updateMessageSendSucceeded&>(*update);
            handle_send_outcome(u.message_, u.old_message_id_, nullptr);
            break;
        }

        case td_api::updateMessageSendFailed::ID: {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            const auto& u = static_cast<const td_api::updateMessageSendFailed&>(*update);
            handle_send_outcome(u.message_, u.old_message_id_, u.error_.get());
            break;
        }

        case td_api::updateNewChat::ID: {
            /* Where the filter learns a chat's type. TDLib guarantees this update before the chat id is returned
               anywhere, so a message from a chat missing here is a protocol violation, dropped by the filter. */
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            const auto& u = static_cast<const td_api::updateNewChat&>(*update);
            if (u.chat_) remember_chat(*u.chat_);
            break;
        }

        case td_api::updateUser::ID: {
            /* How Telegram reports a contact added or removed; the allowlist follows it live, so revoking
               access takes effect without a restart. The same update is where the filter learns the user's type. */
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            const auto& u = static_cast<const td_api::updateUser&>(*update);
            if (u.user_) {
                remember_user(*u.user_);
                apply_contact(*u.user_);
            }
            break;
        }

        default:
            /* updateOption("unix_time") is Telegram's clock: kept for the backlog boundary (see server_unix_time_).
               updateAnimationSearchParameters and the other options are TDLib internals — expected, not errors. */
            if (update->get_id() == td_api::updateOption::ID) {
                // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
                const auto& option = static_cast<const td_api::updateOption&>(*update);
                if (option.name_ == "unix_time" && option.value_ &&
                    option.value_->get_id() == td_api::optionValueInteger::ID) {
                    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
                    server_unix_time_ = static_cast<const td_api::optionValueInteger&>(*option.value_).value_;
                    tel::Trace("channel_tg: server unix_time={}", *server_unix_time_);
                } else {
                    tel::Trace("channel_tg: ignored TDLib option name={}", option.name_);
                }
            } else if (update->get_id() == td_api::updateAnimationSearchParameters::ID) {
                tel::Trace("channel_tg: ignored TDLib internal update id={}", update->get_id());
            } else {
                tel::Debug("channel_tg: unhandled update id={}", update->get_id());
            }
            break;
        }
    }

    void load_contacts() {
        tel::Debug("channel_tg: requesting contacts attempt={}", contacts_attempts_);
        send_tracked_request(RequestKind::contacts, {}, 0, td_api::make_object<td_api::getContacts>());
    }

    /* Receive thread only. Unbounded on purpose: each mirrors what TDLib has named — every chat and user it
       loads, each named once before any message can cite it — and an evicted entry would leave that chat or
       sender rejected for the rest of the session, because TDLib does not repeat itself. */
    void remember_chat(const td_api::chat& chat) {
        const auto type_id = chat.type_ ? chat.type_->get_id() : 0;
        chat_types_[chat.id_] = type_id;
        tel::Trace("channel_tg: updateNewChat chat={} chat_type={}", chat.id_, chat_type_name(type_id));
    }

    void remember_user(const td_api::user& user) {
        const auto type_id = user.type_ ? user.type_->get_id() : 0;
        user_types_[user.id_] = type_id;
        tel::Trace("channel_tg: updateUser user={} user_type={}", user.id_, user_type_name(type_id));
    }

    /* One user's is_contact, as updateUser reports it: added or removed, never a silent change. The husband is
       pinned — he is in the set from construction and stays whatever Telegram says about him.
       Receive thread only. */
    void apply_contact(const td_api::user& user) {
        if (user.id_ == config_.husband_user_id) return;
        if (user.is_contact_) {
            if (contact_user_ids_.insert(user.id_).second) {
                tel::Debug("channel_tg: contact added user={} allowlist_size={}", user.id_, contact_user_ids_.size());
            }
        } else if (contact_user_ids_.erase(user.id_) > 0) {
            tel::Debug("channel_tg: contact removed user={} allowlist_size={}", user.id_, contact_user_ids_.size());
        }
    }

    /* Filter stays closed on failure; retry with capped exponential backoff (2s, 4s, ... 60s) */
    void schedule_contacts_retry() {
        const auto delay = std::chrono::seconds(std::min<std::int64_t>(60, std::int64_t{2} << contacts_attempts_));
        if (contacts_attempts_ < 16) ++contacts_attempts_;
        contacts_retry_at_ = now() + delay;
        tel::Warn("channel_tg: getContacts will be retried in {}s, only husband is allowed meanwhile", delay.count());
    }

    void handle_query_response(std::uint64_t req_id, td_api::object_ptr<td_api::Object> result) {
        if (!result) return;
        /* Whatever the answer says, the request is over; taken first so no entry outlives its response. */
        const auto request = take_request(req_id);
        if (result->get_id() == td_api::error::ID) {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            handle_request_error(req_id, request, static_cast<const td_api::error&>(*result));
            return;
        }
        if (!request) {
            tel::Debug("channel_tg: ignoring success for an untracked request req={} result_id={}", req_id,
                       result->get_id());
            return;
        }
        handle_request_success(*request, *result);
    }

    /* A rejection names the call, the chat and the trace it belonged to, under a core code: the log alone shows what
        failed, for which conversation and why. */
    void handle_request_error(std::uint64_t req_id, const std::optional<PendingRequest>& request,
                              const td_api::error& err) {
        if (err.code_ == 429) pause_outbound(err.message_, request ? name(request->kind) : "untracked");
        if (!request) {
            tel::Error("channel_tg: TDLib error for an untracked request req={} code={} msg={}", req_id, err.code_,
                       err.message_);
            return;
        }
        if (is_login(request->kind)) {
            handle_auth_error(request->kind, err);
            return;
        }
        if (request->kind == RequestKind::proxy_add) {
            /* Rejected over what the link means (the secret's bytes, the server name): core checked its shape.
               Terminal — the direct route is what the proxy was configured to avoid, and it would sit in
               `connecting` for the whole connect budget. */
            const core::Error failure(
                core::ErrorCode::config_invalid,
                fmt::format("telegram.proxy rejected by TDLib: code {} {} — check the link; TDLib would otherwise "
                            "connect directly and stay unreachable",
                            err.code_, err.message_));
            tel::Error("channel_tg: addProxy rejected error_code={} ({}) tdlib code {} {}",
                       static_cast<int>(failure.code), failure.code_name(), err.code_, err.message_);
            mark_authorized(false);
            report_terminal(failure.code, failure.message);
            return;
        }
        const core::Error failure(err.code_ == 429 ? core::ErrorCode::channel_rate_limit : error_code(request->kind),
                                  err.message_, request->trace_id);
        tel::Error("channel_tg: {} rejected trace_id={} chat_id={} error_code={} ({}) tdlib code {} {}",
                   name(request->kind), failure.trace_id, request->chat_id, static_cast<int>(failure.code),
                   failure.code_name(), err.code_, err.message_);
        if (request->kind == RequestKind::contacts) schedule_contacts_retry();
    }

    /* A flood wait throttles the whole account: every outbound request waits for the stated time. A wait already in
        force is only ever extended — a shorter 429 answering a request sent before the pause must not lift it. */
    void pause_outbound(const std::string& message, std::string_view what) {
        const auto cooldown = parse_retry_after(message);
        {
            std::scoped_lock lock(limit_mutex_);
            const auto t = now();
            flood_until_ = std::max(flood_until_.value_or(t), t + cooldown);
        }
        tel::Warn("channel_tg: flood-wait on {} msg='{}' — pausing outbound for {}s", what, message, cooldown.count());
    }

    /* Success payloads are applied by what was asked, never by what came back. Login and kickstart requests need
        nothing here: the authorization state that follows is their answer. */
    void handle_request_success(const PendingRequest& request, td_api::Object& result) {
        switch (request.kind) {
        case RequestKind::me:
            if (const auto* user = expect<td_api::user>(result, request)) {
                self_user_id_ = user->id_;
                tel::Info("channel_tg: own user_id={}", self_user_id_);
            }
            break;
        case RequestKind::contacts:
            if (const auto* contacts = expect<td_api::users>(result, request)) {
                /* Rebuilt from scratch: an id admitted by an earlier authorisation has no claim on this one, so
                   nothing from the previous set survives the load. The husband goes back first. */
                contact_user_ids_.clear();
                if (config_.husband_user_id != 0) contact_user_ids_.insert(config_.husband_user_id);
                contact_user_ids_.insert(contacts->user_ids_.begin(), contacts->user_ids_.end());
                contacts_loaded_ = true;
                contacts_attempts_ = 0;
                tel::Info("channel_tg: loaded {} contacts, allowlist_size={} husband_user_id={}",
                          contacts->user_ids_.size(), contact_user_ids_.size(), config_.husband_user_id);
            }
            break;
        case RequestKind::send_message:
            /* The answer is the provisional message; the real outcome arrives later as an update keyed by its id. */
            if (const auto* provisional = expect<td_api::message>(result, request)) {
                remember_send(*provisional, request.trace_id);
            }
            break;
        case RequestKind::authorization_state:
        case RequestKind::parameters:
        case RequestKind::qr_code:
        case RequestKind::phone_number:
        case RequestKind::code:
        case RequestKind::password:
        case RequestKind::typing:
        case RequestKind::view_messages:
        case RequestKind::close:
            break;
        case RequestKind::proxy_add:
            if (const auto* added = expect<td_api::addedProxy>(result, request)) {
                tel::Info("channel_tg: proxy enabled by TDLib id={} {}", added->id_, proxy_label_);
            }
            break;
        case RequestKind::proxy_disable:
            if (expect<td_api::ok>(result, request) != nullptr) {
                tel::Debug("channel_tg: direct connection — no proxy is configured");
            }
            break;
        }
    }

    /* TDLib answers a request with one fixed type; anything else is a protocol surprise and is dropped, never cast. */
    template <typename Result>
    [[nodiscard]] const Result* expect(const td_api::Object& result, const PendingRequest& request) const {
        if (result.get_id() == Result::ID) {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            return &static_cast<const Result&>(result);
        }
        tel::Error("channel_tg: {} answered with result_id={} instead of {} — ignored trace_id={} chat_id={}",
                   name(request.kind), result.get_id(), Result::ID, request.trace_id, request.chat_id);
        return nullptr;
    }

    /* The outcome of a sent message arrives as an update keyed by the provisional message sendMessage answered with;
        its trace id waits here for that update. Receive thread only. Bounded like the request table: a message whose
        outcome never arrives must not keep its entry forever, and past the cap the oldest loses its trace id. */
    void remember_send(const td_api::message& provisional, const TraceId& trace_id) {
        if (inflight_sends_.size() >= kMaxInflightSends) inflight_sends_.pop_front();
        inflight_sends_.push_back(InflightSend{provisional.chat_id_, provisional.id_, trace_id});
    }

    [[nodiscard]] TraceId take_send_trace(ChatId chat_id, MessageId provisional_id) {
        const auto it = std::ranges::find_if(inflight_sends_, [&](const InflightSend& s) {
            return s.chat_id == chat_id && s.provisional_id == provisional_id;
        });
        if (it == inflight_sends_.end()) return {};
        auto trace_id = std::move(it->trace_id);
        inflight_sends_.erase(it);
        return trace_id;
    }

    /* The real outcome of a sendMessage, by the provisional id it answered with (TDLib reports 0 when the id never
        changed). Counted whatever TDLib says; the trace id is in the log when the entry still exists. */
    void handle_send_outcome(const td_api::object_ptr<td_api::message>& message, MessageId old_message_id,
                             const td_api::error* error) {
        const ChatId chat_id = message ? message->chat_id_ : 0;
        const MessageId message_id = message ? message->id_ : old_message_id;
        const auto provisional_id = old_message_id != 0 ? old_message_id : message_id;
        const auto trace_id = message ? take_send_trace(chat_id, provisional_id) : TraceId{};
        if (error == nullptr) {
            tel::Debug("channel_tg: message send succeeded chat_id={} msg={} trace_id={}", chat_id, message_id,
                       trace_id);
            telemetry_->message_sent(core::SendStatus::ok);
            return;
        }
        const core::Error failure(core::ErrorCode::channel_send_fail, error->message_, trace_id);
        tel::Error("channel_tg: message send failed chat_id={} msg={} trace_id={} error_code={} ({}) tdlib code {} {}",
                   chat_id, message_id, failure.trace_id, static_cast<int>(failure.code), failure.code_name(),
                   error->code_, error->message_);
        telemetry_->message_sent(core::SendStatus::error);
    }

    /* Filtered counts every inbound drop: allowlist, dedupe, backlog, empty text, rate limit.
       Our own sent messages echo back as updateNewMessage; they are not inbound traffic. */
    void handle_new_message(td_api::object_ptr<td_api::message> msg) {
        /* Inbound traffic has ended (stop_accepting()): counted like any other message that was not accepted, so
           the operator sees in the log and the metric what the shutdown cost. */
        if (!accepting_) {
            tel::Info("channel_tg: dropped — shutting down chat={} msg={}", msg->chat_id_, msg->id_);
            if (!msg->is_outgoing_) telemetry_->message_received(core::ReceiveStatus::filtered);
            return;
        }
        if (!accept_message(*msg)) {
            if (!msg->is_outgoing_) telemetry_->message_received(core::ReceiveStatus::filtered);
            return;
        }

        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto& text_content = static_cast<const td_api::messageText&>(*msg->content_);
        const std::string text = text_content.text_ ? text_content.text_->text_ : "";

        if (text.empty()) {
            tel::Warn("channel_tg: dropped — empty text chat={} msg={}", msg->chat_id_, msg->id_);
            telemetry_->message_received(core::ReceiveStatus::filtered);
            return;
        }

        /* Throttle before any side effect: no read receipt, no bus event, no reply for flooders. */
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto sender_uid = static_cast<const td_api::messageSenderUser&>(*msg->sender_id_).user_id_;
        if (!allow_sender(sender_uid)) {
            telemetry_->message_received(core::ReceiveStatus::filtered);
            return;
        }

        const TraceId tid = trace_id_fn_();
        tel::Info("channel_tg: accepted msg chat={} msg={} trace={} text_len={}", msg->chat_id_, msg->id_, tid,
                  text.size());

        core::channel::MessageReceivedEvent evt;
        evt.trace_id = tid;
        evt.message.chat_id = msg->chat_id_;
        evt.message.message_id = msg->id_;
        /* Unconditional: accept_message() dropped every sender that is not a user, so sender_uid is a UserId. */
        evt.message.sender_user_id = sender_uid;
        evt.message.received_at = std::chrono::sys_seconds{std::chrono::seconds{msg->date_}};
        evt.message.text = text;

        /* Mark as viewed — tells Telegram we've read the message; fire-and-forget */
        tel::Trace("channel_tg: view_messages chat={} msg={}", msg->chat_id_, msg->id_);
        auto view_req = td_api::make_object<td_api::viewMessages>();
        view_req->chat_id_ = msg->chat_id_;
        view_req->message_ids_.push_back(msg->id_);
        view_req->force_read_ = true;
        send_request(RequestKind::view_messages, tid, msg->chat_id_, std::move(view_req));

        record_seen(*msg);
        bus_->publish(evt);
        telemetry_->message_received(core::ReceiveStatus::accepted);
        tel::Debug("channel_tg: published MessageReceivedEvent trace={}", tid);
    }

    /* The channel is permanently dead: tell the app once, through the bus, so it can exit and let the supervisor
       restart it. Once inbound traffic has ended the process is already stopping, and TDLib closing is on purpose:
       neither is an error. */
    void report_terminal(core::ErrorCode code, std::string message) {
        if (!accepting_ || terminal_reported_.exchange(true)) return;
        const core::Error err(code, std::move(message));
        tel::Critical("channel_tg: terminal state error_code={} ({}): {}", static_cast<int>(err.code), err.code_name(),
                      err.message);
        core::channel::ChannelErrorEvent evt;
        evt.trace_id = err.trace_id;
        evt.code = err.code;
        evt.message = err.message;
        bus_->publish(evt);
    }

    /* Single writer of is_authorized_: the health endpoint must never disagree with the send guard. */
    void mark_authorized(bool value) {
        is_authorized_ = value;
        telemetry_->set_authorized(value);
    }

    /* Opens a fresh connect window of connect_timeout_sec. Receive thread only. */
    void arm_connect_deadline() { connect_deadline_at_ = now() + std::chrono::seconds(config_.connect_timeout_sec); }

    std::shared_ptr<aw::tobus::IEventBus> bus_;
    std::shared_ptr<core::ITelemetry> telemetry_;
    /* Created by start(); cancelled first thing in stop(). */
    std::optional<aw::tobus::Subscription> send_sub_;
    std::optional<aw::tobus::Subscription> typing_sub_;
    aw::smlq_sfw::core::TelegramConfig config_;
    qr_renderer_fn qr_renderer_;
    auth_input_fn auth_input_;
    td_client_fn td_client_factory_;

    /* Created by start(); outlives both threads because they are joined before destruction. */
    std::shared_ptr<ITdClient> client_;
    std::thread receive_thread_;
    /* Lifecycle protocol of start()/stop(); see Lifecycle. lifecycle_mutex_ is never held across a co_await. */
    std::mutex lifecycle_mutex_;
    std::condition_variable lifecycle_cv_;
    Lifecycle lifecycle_ = Lifecycle::idle;
    /* Credential prompts: one lazy thread, woken by request_prompt() and joined by stop(). prompt_mutex_ guards
       pending_prompt_ and the thread handle; the provider is called without it. */
    std::thread prompt_thread_;
    std::mutex prompt_mutex_;
    std::condition_variable prompt_cv_;
    std::optional<AuthCredential> pending_prompt_;
    std::stop_source prompt_stop_;
    std::atomic<bool> is_running_{false};
    /* The shutdown, in order: accepting_ false ends inbound traffic and silences report_terminal() (stop_accepting()
        or stop()); closing_ true makes the receive loop run shutdown_step() until it exits (stop()). */
    std::atomic<bool> accepting_{true};
    std::atomic<bool> closing_{false};
    std::atomic<bool> terminal_reported_{false};
    std::atomic<bool> is_authorized_{false};
    std::atomic<std::uint64_t> next_query_id_{1};
    /* Budget of each bounded shutdown step; zero skips the waiting. */
    const std::chrono::milliseconds shutdown_step_timeout_;
    /* shutdown_step()'s progress, receive thread only. */
    bool closing_seen_ = false;
    bool close_sent_ = false;
    SteadyClock::time_point sends_deadline_at_;
    SteadyClock::time_point close_deadline_at_;
    /* Requests in flight by query id, oldest first: sent from the receive thread (kickstart, getMe, getContacts),
       the prompt thread (code, password) and the bus pool (send, typing, viewMessages); answered on the receive
       thread. auth_failures_ counts rejections since the last authorization state. */
    static constexpr std::size_t kMaxPendingRequests = 1024;
    std::mutex requests_mutex_;
    std::map<std::uint64_t, PendingRequest> requests_;
    int auth_failures_ = 0;
    UserId self_user_id_ = 0;
    /* Allowlist: the husband and the contacts, rebuilt on every getContacts answer and kept current by updateUser.
       Written only from the receive thread (and tests); reads happen on the same thread. */
    std::unordered_set<UserId> contact_user_ids_;
    std::atomic<bool> contacts_loaded_{false};
    int contacts_attempts_ = 0;
    std::chrono::steady_clock::time_point contacts_retry_at_;
    /* The td_api ChatType / UserType id by chat id and user id, as updateNewChat and updateUser reported them.
       Receive thread only; see remember_chat for why neither is bounded. */
    std::unordered_map<ChatId, std::int32_t> chat_types_;
    std::unordered_map<UserId, std::int32_t> user_types_;
    /* Sent messages waiting for their outcome update, oldest first, keyed by the provisional message sendMessage
       answered with. Receive thread only. */
    static constexpr std::size_t kMaxInflightSends = 256;
    struct InflightSend {
        ChatId chat_id;
        MessageId provisional_id;
        TraceId trace_id;
    };
    std::deque<InflightSend> inflight_sends_;
    /* Deadline for reaching connectionStateReady, armed in open() and re-armed on every non-ready state; empty
       once ready, after it fired, or when disarmed. Receive thread only. */
    std::chrono::steady_clock::time_point connect_deadline_at_;
    /* Windows of connect_timeout_sec spent without reaching an established state; reset on ready. */
    int connect_windows_spent_ = 0;
    /* Receive iterations in a row that threw; a response handled cleanly resets it. Receive thread only. */
    int receive_failures_ = 0;
    /* "server:port (kind)" of the configured proxy, empty when none: what the log may name. Written in open() before
       the receive thread exists; read on the receive thread only. */
    std::string proxy_label_;
    /* The session database key as bytes TDLib takes; empty when none is configured. Same lifetime as
       proxy_label_: written in open() before the receive thread exists, read by send_params() on that thread. */
    std::string db_key_;

    /* Rate limiting: guarded by limit_mutex_ (inbound on receive thread, outbound on coroutine threads). */
    std::mutex limit_mutex_;
    steady_clock_fn now_fn_; /* declared before the bucket it seeds */
    trace_id_fn trace_id_fn_;
    TokenBucket outbound_bucket_;
    /* sendMessage quotas by chat. Bounded: a command may name any chat, so the map cannot lean on the allowlist. */
    static constexpr std::size_t kMaxChatBuckets = 1024;
    std::unordered_map<ChatId, TokenBucket> chat_buckets_;
    std::unordered_map<UserId, TokenBucket> sender_buckets_;
    std::optional<SteadyClock::time_point> flood_until_;

    /* The messages published in the last kSeenTtl, at most kMaxSeenMessages, oldest first: what is_duplicate()
       consults and record_seen() maintains. Receive thread only. */
    static constexpr std::size_t kMaxSeenMessages = 128;
    static constexpr std::chrono::minutes kSeenTtl{10};
    struct SeenMessage {
        ChatId chat_id;
        MessageId message_id;
        SteadyClock::time_point expires_at;
    };
    std::deque<SeenMessage> seen_messages_;
};

} // namespace

/* ------------------------------------------------------------------ */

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
