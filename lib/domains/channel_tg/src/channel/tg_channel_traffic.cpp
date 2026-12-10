/** @file tg_channel_traffic.cpp TgChannel's traffic: the send path and its refusals (validated, limited,
    registered, sent), the answers to requests by what was asked, the outcome of a sent message, and the inbound
    message from the filter to the bus. The read side's requests are tg_channel_queries.cpp's. */

#include "channel/tg_channel_impl.hpp"

#include "outbound/outbound_policy.hpp"
#include "outbound/outbound_text.hpp"

#include "core/error.hpp"
#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "telemetry/logger.hpp"

#include <fmt/core.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace tel = aw::smlq_sfw::telemetry;

namespace aw::smlq_sfw::channel_tg {

using aw::smlq_sfw::core::ChatId;
using aw::smlq_sfw::core::MessageId;
using aw::smlq_sfw::core::TraceId;

void TgChannel::send(core::channel::OutgoingMessage message, TraceId trace_id) {
    /* A delivery already spawned when stop() cancelled the subscriptions still runs. It must not reach a client
       that is being torn down, and it has nowhere left to go: dropped through the same line as a send to a channel
       that is not authorised. */
    const auto client = client_snapshot();
    if (closing_ || !client) {
        reject_unauthorized("send", trace_id, message.chat_id);
        telemetry_->message_sent(core::SendStatus::dropped);
        return;
    }
    if (const auto rejection = validate_outbound(message, is_authorized_)) {
        switch (*rejection) {
        case SendRejection::empty_text:
            reject_send(message, trace_id, "empty text");
            return;
        case SendRejection::attachments:
            reject_send(message, trace_id,
                        fmt::format("{} attachment(s) — this build sends text only", message.attachments.size()));
            return;
        case SendRejection::not_authorized:
            reject_unauthorized("send", trace_id, message.chat_id);
            telemetry_->message_sent(core::SendStatus::dropped);
            return;
        }
    }

    const auto parts = split_message_text(message.text);
    if (parts.size() > 1) {
        tel::Debug("channel_tg: text over Telegram's limit — sending in {} parts chat_id={} trace_id={}", parts.size(),
                   message.chat_id, trace_id);
    }
    for (std::size_t i = 0; i < parts.size(); ++i) {
        const auto& part = parts.at(i);
        tel::Debug("channel_tg: sending text chat_id={} trace_id={} len={}", message.chat_id, trace_id, part.size());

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

void TgChannel::send_typing(ChatId chat_id, TraceId trace_id) {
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

void TgChannel::reject_send(const core::channel::OutgoingMessage& message, const TraceId& trace_id,
                            std::string reason) {
    const core::Error err(core::ErrorCode::channel_send_fail, std::move(reason), trace_id);
    tel::Error("channel_tg: sendMessage rejected trace_id={} chat_id={} error_code={} ({}) — {}", err.trace_id,
               message.chat_id, static_cast<int>(err.code), err.code_name(), err.message);
    telemetry_->message_sent(core::SendStatus::dropped);
}

void TgChannel::reject_unauthorized(std::string_view what, const TraceId& trace_id, ChatId chat_id) {
    const core::Error err(core::ErrorCode::channel_auth_fail, "not authorized", trace_id);
    tel::Error("channel_tg: {} rejected trace_id={} chat_id={} error_code={} ({}) — {}", what, err.trace_id, chat_id,
               static_cast<int>(err.code), err.code_name(), err.message);
}

void TgChannel::send_request(RequestKind kind, const TraceId& trace_id, ChatId chat_id,
                             td_api::object_ptr<td_api::Function> request) {
    const auto refusal =
        outbound_limiter_.allow(kind == RequestKind::send_message ? std::optional{chat_id} : std::nullopt);
    if (refusal) {
        log_rate_limited(request_name(kind), trace_id, chat_id, *refusal);
        if (kind == RequestKind::send_message) telemetry_->message_sent(core::SendStatus::dropped);
        return;
    }
    send_tracked_request(kind, trace_id, chat_id, std::move(request));
}

bool TgChannel::register_and_send(RequestKind kind, const TraceId& trace_id, ChatId chat_id, std::uint64_t slot,
                                  td_api::object_ptr<td_api::Function> request) {
    /* One snapshot for the whole call: stop() resets the member after the joins, and a delivery that is already
       running would otherwise read it concurrently. The local keeps the client alive until the send returns. */
    const auto client = client_snapshot();
    if (!client) return false;
    const auto registration = request_tracker_.register_request(kind, trace_id, chat_id, slot);
    if (registration.forgotten_id != 0) {
        tel::Warn("channel_tg: {} requests in flight — req={} is forgotten and its answer will be untracked",
                  RequestTracker::kMaxPendingRequests, registration.forgotten_id);
    }
    client->send(registration.id, std::move(request));
    return true;
}

void TgChannel::send_tracked_request(RequestKind kind, const TraceId& trace_id, ChatId chat_id,
                                     td_api::object_ptr<td_api::Function> request, std::uint64_t slot) {
    if (register_and_send(kind, trace_id, chat_id, slot, std::move(request))) return;
    const core::Error err(core::ErrorCode::channel_send_fail, "no TDLib client — the channel is not running", trace_id);
    tel::Error("channel_tg: {} dropped trace_id={} chat_id={} error_code={} ({}) — {}", request_name(kind),
               err.trace_id, chat_id, static_cast<int>(err.code), err.code_name(), err.message);
    if (kind == RequestKind::send_message) telemetry_->message_sent(core::SendStatus::dropped);
}

void TgChannel::log_rate_limited(std::string_view what, const TraceId& trace_id, ChatId chat_id,
                                 const Refusal& refusal) {
    const core::Error err(core::ErrorCode::channel_rate_limit, "", trace_id);
    tel::Warn("channel_tg: {} dropped trace_id={} chat_id={} error_code={} ({}) — {} ({}ms left)", what, err.trace_id,
              chat_id, static_cast<int>(err.code), err.code_name(), refusal.gate, refusal.wait.count());
}

void TgChannel::load_contacts() {
    tel::Debug("channel_tg: requesting contacts attempt={}", contacts_attempts_);
    send_tracked_request(RequestKind::contacts, {}, 0, td_api::make_object<td_api::getContacts>());
}

void TgChannel::schedule_contacts_retry() {
    const auto delay = std::chrono::seconds(std::min<std::int64_t>(60, std::int64_t{2} << contacts_attempts_));
    if (contacts_attempts_ < 16) ++contacts_attempts_;
    contacts_retry_at_ = now() + delay;
    tel::Warn("channel_tg: getContacts will be retried in {}s, only husband is allowed meanwhile", delay.count());
}

void TgChannel::handle_query_response(std::uint64_t req_id, td_api::object_ptr<td_api::Object> result) {
    if (!result) return;
    /* Whatever the answer says, the request is over; taken first so no entry outlives its response. */
    const auto request = request_tracker_.take(req_id);
    if (result->get_id() == td_api::error::ID) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto& err = static_cast<const td_api::error&>(*result);
        /* A query's refusal is the coroutine's to log, once, under the code its seam defines. */
        if (request && request->slot != 0) {
            reject_query(request->slot, err.code_);
            return;
        }
        handle_request_error(req_id, request, err);
        return;
    }
    if (!request) {
        tel::Debug("channel_tg: ignoring success for an untracked request req={} result_id={}", req_id,
                   result->get_id());
        return;
    }
    /* A slot means a coroutine asked: its answer is handed over, and never applied to the channel's state here. */
    if (request->slot != 0) {
        settle_query(request->slot, std::move(result));
        return;
    }
    handle_request_success(*request, *result);
}

void TgChannel::handle_request_error(std::uint64_t req_id, const std::optional<PendingRequest>& request,
                                     const td_api::error& err) {
    if (err.code_ == 429) {
        const auto cooldown = outbound_limiter_.pause_for(err.message_);
        tel::Warn("channel_tg: flood-wait on {} msg='{}' — pausing outbound for {}s{}",
                  request ? request_name(request->kind) : "untracked", err.message_, cooldown.applied.count(),
                  cooldown.capped ? " (Telegram asked for more; capped at 1h)" : "");
    }
    if (!request) {
        tel::Error("channel_tg: TDLib error for an untracked request req={} code={} msg={}", req_id, err.code_,
                   err.message_);
        return;
    }
    if (is_login_request(request->kind)) {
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
        tel::Error("channel_tg: addProxy rejected error_code={} ({}) tdlib code {} {}", static_cast<int>(failure.code),
                   failure.code_name(), err.code_, err.message_);
        mark_authorized(false);
        report_terminal(failure.code, failure.message);
        return;
    }
    const core::Error failure(err.code_ == 429 ? core::ErrorCode::channel_rate_limit
                                               : request_error_code(request->kind),
                              err.message_, request->trace_id);
    tel::Error("channel_tg: {} rejected trace_id={} chat_id={} error_code={} ({}) tdlib code {} {}",
               request_name(request->kind), failure.trace_id, request->chat_id, static_cast<int>(failure.code),
               failure.code_name(), err.code_, err.message_);
    if (request->kind == RequestKind::contacts) schedule_contacts_retry();
}

void TgChannel::handle_request_success(const PendingRequest& request, td_api::Object& result) {
    switch (request.kind) {
    case RequestKind::me:
        if (const auto* user = expect<td_api::user>(result, request)) {
            roster_.set_self(user->id_);
            tel::Info("channel_tg: own user_id={}", roster_.self());
        }
        break;
    case RequestKind::contacts:
        if (const auto* contacts = expect<td_api::users>(result, request)) {
            /* Rebuilt from scratch: an id admitted by an earlier authorisation has no claim on this one, so
               nothing from the previous set survives the load. The husband goes back first. */
            roster_.rebuild_contacts(contacts->user_ids_);
            prune_sender_buckets();
            contacts_loaded_ = true;
            contacts_attempts_ = 0;
            tel::Info("channel_tg: loaded {} contacts, allowlist_size={} husband_user_id={}",
                      contacts->user_ids_.size(), roster_.allowlist_size(), config_.husband_user_id);
        }
        break;
    case RequestKind::send_message:
        /* The answer is the provisional message; the real outcome arrives later as an update keyed by its id. */
        if (const auto* provisional = expect<td_api::message>(result, request)) {
            inflight_sends_.remember(provisional->chat_id_, provisional->id_, request.trace_id);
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
    /* A query's answer never comes through here: a slot means a coroutine asked, and handle_query_response hands it
       over before this point. The cases stay so the switch remains exhaustive over every kind. */
    case RequestKind::list_chats:
    case RequestKind::chat_info:
    case RequestKind::chat_history:
    case RequestKind::search_messages:
    case RequestKind::search_chats:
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

template <typename Result>
const Result* TgChannel::expect(const td_api::Object& result, const PendingRequest& request) const {
    if (result.get_id() == Result::ID) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        return &static_cast<const Result&>(result);
    }
    tel::Error("channel_tg: {} answered with result_id={} instead of {} — ignored trace_id={} chat_id={}",
               request_name(request.kind), result.get_id(), Result::ID, request.trace_id, request.chat_id);
    return nullptr;
}

void TgChannel::handle_send_outcome(const td_api::object_ptr<td_api::message>& message, MessageId old_message_id,
                                    const td_api::error* error) {
    const ChatId chat_id = message ? message->chat_id_ : 0;
    const MessageId message_id = message ? message->id_ : old_message_id;
    const auto provisional_id = old_message_id != 0 ? old_message_id : message_id;
    /* An outcome without its message names no chat, so the provisional id alone identifies the send — and frees its
       entry: left in the list, it would be a pending send that the next stop() waits its first budget for. */
    const auto trace_id =
        message ? inflight_sends_.take_trace(chat_id, provisional_id) : inflight_sends_.take_by_id(provisional_id);
    if (error == nullptr) {
        tel::Debug("channel_tg: message send succeeded chat_id={} msg={} trace_id={}", chat_id, message_id, trace_id);
        telemetry_->message_sent(core::SendStatus::ok);
        /* The send outcome is the only place the bot's own message id and date exist: Memory stores the reply under
           this id, never a synthetic one. A text-only reply is the only thing this build sends. */
        if (message && message->content_ && message->content_->get_id() == td_api::messageText::ID) {
            // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
            const auto& content = static_cast<const td_api::messageText&>(*message->content_);
            core::channel::MessageSentEvent sent;
            sent.trace_id = trace_id;
            sent.chat_id = message->chat_id_;
            sent.message_id = message->id_;
            if (const auto* sender = user_sender_of(*message); sender != nullptr) {
                sent.sender_user_id = sender->user_id_;
            }
            sent.sent_at = core::Timestamp{std::chrono::seconds{static_cast<std::int64_t>(message->date_)}};
            if (content.text_) sent.text = content.text_->text_;
            bus_->publish(std::move(sent));
        }
        return;
    }
    const core::Error failure(core::ErrorCode::channel_send_fail, error->message_, trace_id);
    tel::Error("channel_tg: message send failed chat_id={} msg={} trace_id={} error_code={} ({}) tdlib code {} {}",
               chat_id, message_id, failure.trace_id, static_cast<int>(failure.code), failure.code_name(), error->code_,
               error->message_);
    telemetry_->message_sent(core::SendStatus::error);
}

const td_api::messageSenderUser* TgChannel::user_sender_of(const td_api::message& msg) {
    if (!msg.sender_id_ || msg.sender_id_->get_id() != td_api::messageSenderUser::ID) return nullptr;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
    return static_cast<const td_api::messageSenderUser*>(msg.sender_id_.get());
}

InboundFacts TgChannel::facts_of(const td_api::message& msg, const td_api::messageSenderUser* sender) const {
    const auto self = roster_.self();
    return {
        .is_outgoing = msg.is_outgoing_,
        .is_self = sender != nullptr && self != 0 && sender->user_id_ == self,
        .chat_kind = roster_.chat_kind(msg.chat_id_),
        .user_sender = sender != nullptr,
        .sender_kind = sender != nullptr ? roster_.sender_kind(sender->user_id_) : std::nullopt,
        .admitted = sender != nullptr && roster_.is_admitted(sender->user_id_),
        .has_text = msg.content_ && msg.content_->get_id() == td_api::messageText::ID,
        .backlog_boundary = backlog_boundary_,
        .date = static_cast<std::int64_t>(msg.date_),
        .duplicate = seen_.contains(msg.chat_id_, msg.id_, now()),
    };
}

void TgChannel::log_drop(DropReason reason, const td_api::message& msg, core::UserId sender_uid,
                         const InboundFacts& facts) const {
    /* A line names only the facts its reason checked: not_private the chat kind, not_regular the sender kind,
       backlog the boundary. decide() tested each before choosing the reason, so the access is safe; the checker
       cannot see that contract from here. */
    // NOLINTBEGIN(bugprone-unchecked-optional-access)
    switch (reason) {
    case DropReason::outgoing:
        tel::Trace("channel_tg: filter drop — is_outgoing chat={} msg={}", msg.chat_id_, msg.id_);
        break;
    case DropReason::self_sent:
        tel::Trace("channel_tg: filter drop — self-sent chat={} msg={}", msg.chat_id_, msg.id_);
        break;
    case DropReason::chat_unknown:
        tel::Debug("channel_tg: filter drop — chat type not known yet chat={} msg={}", msg.chat_id_, msg.id_);
        break;
    case DropReason::not_private:
        tel::Debug("channel_tg: filter drop — not a private chat chat={} msg={} chat_type={}", msg.chat_id_, msg.id_,
                   kind_name(facts.chat_kind.value()));
        break;
    case DropReason::non_user_sender:
        tel::Debug("channel_tg: filter drop — non-user sender chat={} msg={}", msg.chat_id_, msg.id_);
        break;
    case DropReason::sender_unknown:
        tel::Debug("channel_tg: filter drop — sender type not known yet chat={} msg={} sender={}", msg.chat_id_,
                   msg.id_, sender_uid);
        break;
    case DropReason::not_regular:
        tel::Debug("channel_tg: filter drop — sender is not a regular user chat={} msg={} sender={} user_type={}",
                   msg.chat_id_, msg.id_, sender_uid, kind_name(facts.sender_kind.value()));
        break;
    case DropReason::not_admitted:
        tel::Debug("channel_tg: filter drop — sender not allowed chat={} sender={} contacts_loaded={}", msg.chat_id_,
                   sender_uid, contacts_loaded_.load());
        break;
    case DropReason::non_text:
        tel::Trace("channel_tg: filter drop — non-text content chat={} msg={}", msg.chat_id_, msg.id_);
        break;
    case DropReason::before_ready:
        tel::Debug("channel_tg: filter drop — backlog before the session was ready chat={} msg={}", msg.chat_id_,
                   msg.id_);
        break;
    case DropReason::backlog:
        tel::Debug("channel_tg: filter drop — backlog msg age={}s chat={} msg={}",
                   facts.backlog_boundary.value() - facts.date, msg.chat_id_, msg.id_);
        break;
    case DropReason::duplicate:
        tel::Trace("channel_tg: filter drop — duplicate chat={} msg={}", msg.chat_id_, msg.id_);
        break;
    }
    // NOLINTEND(bugprone-unchecked-optional-access)
}

bool TgChannel::accept_message(const td_api::message& msg) const {
    const auto* sender = user_sender_of(msg);
    const InboundFacts facts = facts_of(msg, sender);
    const auto drop = decide(facts);
    if (!drop) return true;
    log_drop(*drop, msg, sender != nullptr ? sender->user_id_ : core::UserId{0}, facts);
    return false;
}

void TgChannel::handle_new_message(td_api::object_ptr<td_api::message> msg) {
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
    /* Unconditional: the policy dropped every sender that is not a user, so the sender is a user. */
    const auto sender_uid = user_sender_of(*msg)->user_id_;
    if (const auto cooldown = sender_limiter_.allow(sender_uid)) {
        tel::Warn("channel_tg: rate limit — dropped message sender_uid={} cooldown={}ms", sender_uid,
                  cooldown->count());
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
    /* Unconditional: the policy dropped every sender that is not a user, so sender_uid is a UserId. */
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

    /* Recorded only once the publish went through: a bus that refused the event has not delivered the message, so the
       same message arriving again must still be answerable instead of looking like a duplicate. */
    bus_->publish(evt);
    seen_.record(msg->chat_id_, msg->id_, now());
    telemetry_->message_received(core::ReceiveStatus::accepted);
    tel::Debug("channel_tg: published MessageReceivedEvent trace={}", tid);
}

} // namespace aw::smlq_sfw::channel_tg
