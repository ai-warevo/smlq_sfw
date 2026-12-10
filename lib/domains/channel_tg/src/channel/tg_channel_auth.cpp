/** @file tg_channel_auth.cpp TgChannel's login: the update dispatcher routing what TDLib volunteers, the
    authorization state machine, the prompts and their retry limit, the proxy and the session parameters, the QR
    link path — until the session is ready. */

#include "channel/tg_channel_impl.hpp"

#include "auth/auth_helpers.hpp"
#include "inbound/inbound_policy.hpp"
#include "inbound/roster.hpp"

#include "core/error.hpp"
#include "platform/secret_string.hpp"
#include "smlq_sfw/build_info.hpp"
#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::channel_tg {

std::optional<core::ProxyConfig> TgChannel::parse_proxy() {
    if (config_.proxy.empty()) return std::nullopt;
    /* Unreachable after core's validation; fail closed like any other start failure. */
    auto proxy = core::parse_proxy_link(config_.proxy);
    if (!proxy) {
        tel::Critical("channel_tg: telegram.proxy is not a valid link: {}", proxy.error());
        throw std::runtime_error(proxy.error());
    }
    /* The label is what the log may show: never the secret or the credentials. Built before the parsed value is
       handed over, because make_td_proxy moves its strings away. */
    proxy_label_ = fmt::format("{}:{} ({})", proxy->server, proxy->port,
                               proxy->kind == core::ProxyConfig::Kind::mtproto ? "mtproto" : "socks5");
    return std::move(*proxy);
}

void TgChannel::apply_proxy(std::optional<core::ProxyConfig> proxy) {
    if (!proxy) {
        tel::Debug("channel_tg: no proxy configured — disabling any TDLib remembered");
        send_tracked_request(RequestKind::proxy_disable, {}, 0, td_api::make_object<td_api::disableProxy>());
        return;
    }
    tel::Info("channel_tg: enabling proxy {}", proxy_label_);
    auto request = td_api::make_object<td_api::addProxy>();
    request->proxy_ = make_td_proxy(std::move(*proxy));
    request->enable_ = true;
    send_tracked_request(RequestKind::proxy_add, {}, 0, std::move(request));
}

std::string TgChannel::unreachable_hint() const {
    if (proxy_label_.empty()) {
        return "the network is the suspect (blocked? DNS?). Use a VPN or a proxy and restart";
    }
    return fmt::format("the proxy {} is the suspect (running? reachable from here? link still valid?) — fix "
                       "telegram.proxy and restart",
                       proxy_label_);
}

void TgChannel::send_params() {
    tel::Debug("channel_tg: auth — sending TDLib parameters");
    auto p = td_api::make_object<td_api::setTdlibParameters>();
    p->use_test_dc_ = false;
    p->database_directory_ = config_.tdlib_db_path;
    /* Empty means TDLib's own default key; whatever is here was decoded in open() and is handed over as TDLib's
       copy, which it keeps for the session. */
    p->database_encryption_key_ = std::string{db_key_.view()};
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

void TgChannel::reject_auth_state(std::string_view state, std::string action) {
    const core::Error err(core::ErrorCode::channel_auth_fail,
                          fmt::format("cannot handle authorization state {}: {}", state, action));
    tel::Error("channel_tg: auth — error_code={} ({}) — {}", static_cast<int>(err.code), err.code_name(), err.message);
    mark_authorized(false);
    report_terminal(err.code, err.message);
}

void TgChannel::handle_auth_state(td_api::object_ptr<td_api::AuthorizationState> state) {
    if (!state) return;
    /* A new state means TDLib moved on or asked afresh: the rejection count starts over. */
    auth_failures_ = 0;

    switch (state->get_id()) {
    case td_api::authorizationStateWaitTdlibParameters::ID:
        tel::Info("channel_tg: auth — wait_tdlib_parameters");
        send_params();
        break;

    case td_api::authorizationStateWaitPhoneNumber::ID: {
        /* The login is chosen in the config, not by what goes wrong at runtime: a set telegram.phone logs in by
           the code Telegram sends to it, an empty one by QR. There is no fallback from one to the other — a
           rejected number is terminal, naming the setting, instead of a QR printed where nobody can scan it. The
           number is a secret for the log like api_hash: the line says which login this is, never to whom. */
        if (config_.phone.empty()) {
            tel::Info("channel_tg: auth — wait_phone_number, requesting QR (telegram.phone is not set)");
            send_tracked_request(RequestKind::qr_code, {}, 0,
                                 td_api::make_object<td_api::requestQrCodeAuthentication>());
            break;
        }
        tel::Info("channel_tg: auth — wait_phone_number, logging in with telegram.phone; Telegram sends the code to "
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

void TgChannel::handle_auth_error(RequestKind kind, const td_api::error& err) {
    core::Error failure(core::ErrorCode::channel_auth_fail,
                        fmt::format("{} rejected: tdlib code {} {}", request_name(kind), err.code_, err.message_));
    const auto prompt = request_credential(kind);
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

std::string TgChannel::parameters_remedy(const td_api::error& err) const {
    if (err.code_ == 401) {
        return fmt::format(" — the session in '{}' was created with a different telegram.tdlib_db_key (or with "
                           "none): restore that key, or move the directory aside and start again to log in by QR",
                           config_.tdlib_db_path);
    }
    return " — check telegram.api_id, telegram.api_hash and that no other instance uses the session directory";
}

void TgChannel::request_prompt(AuthCredential kind) {
    prompt_thread_.request(kind, [this, kind](std::optional<platform::SecretString> value) {
        const char* what = credential_name(kind);
        if (value && !value->empty()) {
            tel::Info("channel_tg: auth — {} submitted", what);
            /* TDLib's field is a copy it owns, and the temporary that fills it dies unwiped; the terminal driver keeps
               its own line buffer too. */
            /* ponytail: TDLib and the tty keep their own copies — mlock/PR_SET_DUMPABLE if a core dump enters scope. */
            if (kind == AuthCredential::code) {
                send_tracked_request(RequestKind::code, {}, 0,
                                     td_api::make_object<td_api::checkAuthenticationCode>(std::string{value->view()}));
            } else {
                send_tracked_request(
                    RequestKind::password, {}, 0,
                    td_api::make_object<td_api::checkAuthenticationPassword>(std::string{value->view()}));
            }
            return;
        }
        /* Without a credential the session can never become ready: fail closed so the supervisor and the health
           check see a dead process instead of a silent "authorized=0" that never changes. */
        const core::Error err(core::ErrorCode::channel_auth_fail,
                              fmt::format("no {} entered (no console, EOF or empty input) — complete the first login "
                                          "interactively, see README 'First-time login'",
                                          what));
        tel::Error("channel_tg: auth — input unavailable error_code={} ({})", static_cast<int>(err.code),
                   err.code_name());
        mark_authorized(false);
        report_terminal(err.code, err.message);
    });
}

void TgChannel::handle_update_impl(td_api::object_ptr<td_api::Object> update) {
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
            tel::Debug("channel_tg: updateNewMessage chat={} msg={} outgoing={}", u.message_->chat_id_, u.message_->id_,
                       u.message_->is_outgoing_);
            handle_new_message(std::move(u.message_));
        }
        break;
    }

    case td_api::updateFile::ID: {
        /* The other half of a download: a file's state arrives as an update, never as the answer to the request that
           started it, so the query waiting for the bytes is settled here. */
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto& u = static_cast<const td_api::updateFile&>(*update);
        if (u.file_ && queries_) queries_->on_file(*u.file_);
        break;
    }

    case td_api::updateConnectionState::ID: {
        /* The socket's state decides whether TDLib can deliver anything at all; without this line a
           session that is authorised but WaitingForNetwork looks identical to a working one. */
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto& cs = static_cast<const td_api::updateConnectionState&>(*update);
        /* Guarded like every sibling update: TDLib always reports a state, and one without it says nothing about
           the connection — dereferencing it would end the receive thread. */
        if (!cs.state_) {
            tel::Debug("channel_tg: updateConnectionState without a state — ignored");
            return;
        }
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
        if (u.chat_) {
            const auto kind = u.chat_->type_ ? chat_kind_of(*u.chat_->type_) : ChatKind::unknown;
            roster_.remember_chat(u.chat_->id_, kind);
            tel::Trace("channel_tg: updateNewChat chat={} chat_type={}", u.chat_->id_, kind_name(kind));
        }
        break;
    }

    case td_api::updateUser::ID: {
        /* How Telegram reports a contact added or removed; the allowlist follows it live, so revoking
           access takes effect without a restart. The same update is where the filter learns the user's type. */
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto& u = static_cast<const td_api::updateUser&>(*update);
        if (u.user_) {
            const auto kind = u.user_->type_ ? sender_kind_of(*u.user_->type_) : SenderKind::unknown;
            roster_.remember_user(u.user_->id_, kind);
            tel::Trace("channel_tg: updateUser user={} user_type={}", u.user_->id_, kind_name(kind));
            const auto change = roster_.apply_contact(u.user_->id_, u.user_->is_contact_);
            if (change == Roster::ContactChange::added) {
                tel::Debug("channel_tg: contact added user={} allowlist_size={}", u.user_->id_,
                           roster_.allowlist_size());
            } else if (change == Roster::ContactChange::removed) {
                /* The allowlist shrank: the sender's bucket goes with his entry, so re-adding him starts clean. */
                prune_sender_buckets();
                tel::Debug("channel_tg: contact removed user={} allowlist_size={}", u.user_->id_,
                           roster_.allowlist_size());
            }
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
            /* By type name, never by body: an update this build does not know is not reviewed for secrets. */
            const auto text = td_api::to_string(*update);
            tel::Debug("channel_tg: unhandled update {}", std::string_view{text}.substr(0, text.find_first_of(" {")));
        }
        break;
    }
}

} // namespace aw::smlq_sfw::channel_tg
