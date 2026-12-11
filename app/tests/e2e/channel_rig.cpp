/** @file channel_rig.cpp E2eChannel: the real channel over the fake client, and the catalog's ready session */

#include "channel_rig.hpp"

#include "core/events/messaging.hpp"

#include <algorithm>

#include "core/trace_id.hpp"

#include "storage/memory_store_factory.hpp"

#include <fmt/format.h>

#include <stdexcept>
#include <stop_token>
#include <utility>

namespace e2e {

namespace app = aw::smlq_sfw::app;
namespace ctg = aw::smlq_sfw::channel_tg;
namespace platform = aw::smlq_sfw::platform;

namespace {

td_api::object_ptr<td_api::user> make_user(std::int64_t id) {
    auto user = td_api::make_object<td_api::user>();
    user->id_ = id;
    user->type_ = td_api::make_object<td_api::userTypeRegular>();
    return user;
}

} // namespace

E2eChannel::E2eChannel(ChannelOptions options)
    : options_(std::move(options)),
      telemetry_(make_telemetry()),
      bus_(std::make_shared<aw::tobus::InProcessBus>()) {
    auto store = aw::smlq_sfw::infra::storage::create_memory_store(db_.path(), telemetry_);
    if (!store) throw std::runtime_error("e2e: conversation store failed: " + store.error().message);
    store_ = std::move(*store);
    td_ = std::make_shared<ctg_test::FakeTdClient>();
    clock_ = options_.clock ? options_.clock : std::make_shared<ctg_test::FakeClock>();
    llm_ = std::make_shared<ChannelLlm>();
    config_ = options_.config;
    config_.husband_user_id = options_.husband;
    config_.tdlib_db_path = db_.path() + ".tdlib";
    auto auth_input = options_.auth_input;
    if (!auth_input) {
        auth_input = [](ctg::AuthCredential, std::stop_token) -> std::optional<platform::SecretString> {
            return std::nullopt;
        };
    }
    auto parts = ctg_test::make_test_channel(
        bus_, config_, telemetry_, [](const std::string&) -> int { return 0; }, std::move(auth_input),
        [td = td_]() -> std::shared_ptr<ctg::ITdClient> { return td; },
        [c = clock_]() -> std::chrono::steady_clock::time_point { return c->t; },
        core::make_trace_id_fn(std::make_shared<ctg_test::LockedTraceIdSource>()), std::chrono::milliseconds{0},
        options_.media);
    channel_ = std::move(parts.channel);
    queries_ = std::move(parts.queries);
    messages_ = bus_->subscribe<core::channel::MessageReceivedEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [this](core::channel::MessageReceivedEvent event) -> aw::tpl::threading::tasks::Task<void> {
            std::scoped_lock lock(mu_);
            published_.push_back(std::move(event));
            co_return;
        });
    error_sub_ = bus_->subscribe<core::channel::ChannelErrorEvent>(
        // NOLINTNEXTLINE(cppcoreguidelines-avoid-capturing-lambda-coroutines) — never suspends
        [this](core::channel::ChannelErrorEvent event) -> aw::tpl::threading::tasks::Task<void> {
            std::scoped_lock lock(mu_);
            errors_.push_back(std::move(event));
            co_return;
        });
    if (options_.start_writer) {
        writer_ = std::make_unique<app::wiring::MemoryWriter>(bus_, store_, llm_, telemetry_);
        writer_->start();
    }
    channel_->start().wait();
    if (!options_.auto_ready) return;
    ready();
    for (const auto contact : options_.contacts)
        know_user(contact, nullptr, options_.answer_contacts);
    know_user(kSelf);
    know_user(options_.husband);
    settle();
    respond_self();
    if (options_.answer_contacts) answer_contacts(options_.contacts);
    know_chat(kChat, td_api::make_object<td_api::chatTypePrivate>());
    settle();
}

E2eChannel::~E2eChannel() {
    if (writer_) writer_->stop();
    if (channel_) channel_->stop().wait();
    if (messages_) messages_->cancel();
    if (error_sub_) error_sub_->cancel();
}

std::vector<core::channel::MessageReceivedEvent> E2eChannel::published() const {
    std::scoped_lock lock(mu_);
    return published_;
}

std::vector<core::channel::ChannelErrorEvent> E2eChannel::errors() const {
    std::scoped_lock lock(mu_);
    return errors_;
}

void E2eChannel::ready() {
    td_->push_update(td_api::make_object<td_api::updateOption>(
        "unix_time", td_api::make_object<td_api::optionValueInteger>(kServerTime)));
    td_->push_update(
        td_api::make_object<td_api::updateAuthorizationState>(td_api::make_object<td_api::authorizationStateReady>()));
    settle();
}

void E2eChannel::ready_again() {
    td_->push_update(
        td_api::make_object<td_api::updateAuthorizationState>(td_api::make_object<td_api::authorizationStateReady>()));
    settle();
}

void E2eChannel::push_auth_state(td_api::object_ptr<td_api::AuthorizationState> state) {
    td_->push_update(td_api::make_object<td_api::updateAuthorizationState>(std::move(state)));
    settle();
}

void E2eChannel::settle() {
    if (!td_->wait_idle(std::chrono::seconds{2})) throw std::runtime_error("e2e: the receive loop did not settle");
    bus_->drain().wait();
}

void E2eChannel::inject(td_api::object_ptr<td_api::message> message) {
    td_->push_update(td_api::make_object<td_api::updateNewMessage>(std::move(message)));
    settle();
}

void E2eChannel::inject_without_drain(td_api::object_ptr<td_api::message> message) {
    td_->push_update(td_api::make_object<td_api::updateNewMessage>(std::move(message)));
    if (!td_->wait_idle(std::chrono::seconds{2})) throw std::runtime_error("e2e: the receive loop did not settle");
}

void E2eChannel::respond_send(std::int64_t provisional, std::int64_t id, std::int32_t date, std::string text,
                              std::int64_t chat) {
    td_->respond<td_api::sendMessage>(message(chat, kSelf, text, provisional, date, /*outgoing=*/true));
    td_->push_update(td_api::make_object<td_api::updateMessageSendSucceeded>(
        message(chat, kSelf, std::move(text), id, date, /*outgoing=*/true), provisional));
    settle();
}

td_api::object_ptr<td_api::message> E2eChannel::message(std::int64_t chat, std::int64_t sender, std::string text,
                                                        std::int64_t id, std::int32_t date, bool outgoing) {
    auto value = td_api::make_object<td_api::message>();
    value->id_ = id;
    value->chat_id_ = chat;
    value->is_outgoing_ = outgoing;
    value->date_ = date;
    value->sender_id_ = td_api::make_object<td_api::messageSenderUser>(sender);
    auto content = td_api::make_object<td_api::messageText>();
    content->text_ = td_api::make_object<td_api::formattedText>();
    content->text_->text_ = std::move(text);
    value->content_ = std::move(content);
    return value;
}

void E2eChannel::know_chat(std::int64_t chat, td_api::object_ptr<td_api::ChatType> type) {
    auto value = td_api::make_object<td_api::chat>();
    value->id_ = chat;
    value->type_ = std::move(type);
    td_->push_update(td_api::make_object<td_api::updateNewChat>(std::move(value)));
}

void E2eChannel::know_user(std::int64_t user, td_api::object_ptr<td_api::UserType> type, bool contact) {
    auto value = make_user(user);
    if (type) value->type_ = std::move(type);
    value->is_contact_ = contact;
    td_->push_update(td_api::make_object<td_api::updateUser>(std::move(value)));
}

void E2eChannel::stop_accepting() {
    channel_->stop_accepting();
    settle();
}

void E2eChannel::publish_send(std::int64_t chat, std::string text) {
    core::channel::SendMessageCommand command;
    command.trace_id = "0123456789abcdef";
    command.message.chat_id = chat;
    command.message.text = std::move(text);
    bus_->publish(std::move(command));
}

void E2eChannel::send_command(std::int64_t chat, std::string text) {
    publish_send(chat, std::move(text));
    settle();
}

void E2eChannel::send_typing(std::int64_t chat) {
    core::channel::SendTypingCommand command;
    command.trace_id = "0123456789abcdef";
    command.chat_id = chat;
    bus_->publish(std::move(command));
    settle();
}

void E2eChannel::respond_send_query_error(std::int32_t code, std::string text) {
    td_->respond<td_api::sendMessage>(td_api::make_object<td_api::error>(code, std::move(text)));
    settle();
}

void E2eChannel::respond_send_error(std::int32_t code, std::string text) {
    const auto provisional = 9200 + send_error_seq_++;
    td_->respond<td_api::sendMessage>(message(0, kSelf, "", provisional, kServerTime, /*outgoing=*/true));
    td_->push_update(td_api::make_object<td_api::updateMessageSendFailed>(
        message(0, kSelf, "", provisional, kServerTime, /*outgoing=*/true), provisional,
        td_api::make_object<td_api::error>(code, std::move(text))));
    settle();
}

std::size_t E2eChannel::count_sent(std::int32_t function_id) const {
    const auto ids = td_->sent_function_ids();
    return static_cast<std::size_t>(std::ranges::count(ids, function_id));
}

void E2eChannel::respond_self() {
    td_->respond<td_api::getMe>(make_user(kSelf));
    settle();
}

void E2eChannel::answer_contacts(std::vector<std::int64_t> ids) {
    auto user_ids = std::move(ids);
    td_->respond<td_api::getContacts>(
        td_api::make_object<td_api::users>(static_cast<std::int32_t>(user_ids.size()), std::move(user_ids)));
    settle();
}

void E2eChannel::reject_contacts(std::int32_t code, std::string message) {
    td_->respond<td_api::getContacts>(td_api::make_object<td_api::error>(code, std::move(message)));
    settle();
}

void E2eChannel::contact_change(std::int64_t user, bool contact) {
    auto value = make_user(user);
    value->is_contact_ = contact;
    td_->push_update(td_api::make_object<td_api::updateUser>(std::move(value)));
    settle();
}

} // namespace e2e
