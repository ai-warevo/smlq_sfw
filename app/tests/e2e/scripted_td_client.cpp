/** @file scripted_td_client.cpp the scenario file, the request trace and the scripted receive stream */

#include "scripted_td_client.hpp"

#include "platform/env.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace td_api = td::td_api;
namespace plat = aw::smlq_sfw::platform;

namespace e2e {

namespace {

std::string env(std::string_view key) {
    // platform::get_env is the one environment access: getenv_s on Windows, where bare getenv is C4996 under /W4.
    auto value = plat::get_env(key);
    if (!value || value->empty()) throw std::runtime_error("e2e: " + std::string{key} + " is not set");
    return *value;
}

std::string function_name(const td_api::Function& request) {
    switch (request.get_id()) {
    case td_api::sendMessage::ID:
        return "sendMessage";
    case td_api::sendChatAction::ID:
        return "sendChatAction";
    case td_api::viewMessages::ID:
        return "viewMessages";
    case td_api::getMe::ID:
        return "getMe";
    case td_api::getContacts::ID:
        return "getContacts";
    case td_api::close::ID:
        return "close";
    default:
        return "function_" + std::to_string(request.get_id());
    }
}

std::string text_of(const td_api::InputMessageContent& content) {
    if (content.get_id() != td_api::inputMessageText::ID) return {};
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
    const auto& text = static_cast<const td_api::inputMessageText&>(content);
    return text.text_ ? text.text_->text_ : std::string{};
}

td_api::object_ptr<td_api::message> make_message(std::int64_t chat, std::int64_t sender, std::int64_t id,
                                                 std::int32_t date, const std::string& text) {
    auto message = td_api::make_object<td_api::message>();
    message->id_ = id;
    message->chat_id_ = chat;
    message->date_ = date;
    message->sender_id_ = td_api::make_object<td_api::messageSenderUser>(sender);
    auto content = td_api::make_object<td_api::messageText>();
    content->text_ = td_api::make_object<td_api::formattedText>();
    content->text_->text_ = text;
    message->content_ = std::move(content);
    return message;
}

td_api::object_ptr<td_api::user> make_user(std::int64_t id, bool contact) {
    auto user = td_api::make_object<td_api::user>();
    user->id_ = id;
    user->is_contact_ = contact;
    user->type_ = td_api::make_object<td_api::userTypeRegular>();
    return user;
}

} // namespace

ScriptedTdClient::ScriptedTdClient() {
    const auto scenario_path = env("SMLQ_E2E_SCENARIO");
    trace_.open(env("SMLQ_E2E_TRACE"), std::ios::out | std::ios::trunc);
    if (!trace_) throw std::runtime_error("e2e: cannot open SMLQ_E2E_TRACE");
    std::ifstream input(scenario_path);
    if (!input) throw std::runtime_error("e2e: cannot read the scenario " + scenario_path);
    nlohmann::json scenario;
    input >> scenario;
    self_ = scenario.value("self", self_);
    husband_ = scenario.value("husband", husband_);
    unix_time_ = scenario.value("unix_time", unix_time_);
    authorize_ = scenario.value("authorize", true);
    chats_ = scenario.value("chats", std::vector<std::int64_t>{});
    contacts_ = scenario.value("contacts", std::vector<std::int64_t>{});
    for (const auto& step : scenario.value("messages", nlohmann::json::array())) {
        steps_.push_back(Step{.chat = step.value("chat", std::int64_t{403}),
                              .id = step.value("id", std::int64_t{0}),
                              .sender = step.value("sender", husband_),
                              .date = step.value("date", unix_time_),
                              .text = step.value("text", std::string{}),
                              .after_ms = step.value("after_ms", 100)});
    }
    driver_ = std::thread([this] { drive(); });
}

ScriptedTdClient::~ScriptedTdClient() {
    {
        std::scoped_lock lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (driver_.joinable()) driver_.join();
}

void ScriptedTdClient::trace(const td_api::Function& request) {
    nlohmann::json line;
    line.emplace("name", function_name(request));
    if (request.get_id() == td_api::sendMessage::ID) {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto& send = static_cast<const td_api::sendMessage&>(request);
        line.emplace("chat_id", send.chat_id_);
        if (send.input_message_content_) line.emplace("text", text_of(*send.input_message_content_));
    }
    std::scoped_lock lock(mutex_);
    trace_ << line.dump() << '\n';
    trace_.flush();
}

void ScriptedTdClient::push(td_api::object_ptr<td_api::Object> object, std::uint64_t request_id) {
    {
        std::scoped_lock lock(mutex_);
        inbox_.push_back(aw::smlq_sfw::channel_tg::TdResponse{request_id, std::move(object)});
    }
    cv_.notify_all();
}

void ScriptedTdClient::respond_message(std::uint64_t request_id, std::int64_t chat, const std::string& text) {
    const auto provisional = next_provisional_++;
    const auto final_id = next_final_++;
    push(make_message(chat, self_, provisional, unix_time_, text), request_id);
    push(td_api::make_object<td_api::updateMessageSendSucceeded>(make_message(chat, self_, final_id, unix_time_, text),
                                                                 provisional));
}

void ScriptedTdClient::send(std::uint64_t request_id, td_api::object_ptr<td_api::Function> request) {
    trace(*request);
    switch (request->get_id()) {
    case td_api::getMe::ID:
        push(make_user(self_, false), request_id);
        break;
    case td_api::getContacts::ID: {
        auto users = td_api::make_object<td_api::users>();
        users->total_count_ = static_cast<std::int32_t>(contacts_.size());
        users->user_ids_ = contacts_;
        push(std::move(users), request_id);
        {
            std::scoped_lock lock(mutex_);
            contacts_ready_ = true;
        }
        cv_.notify_all();
        break;
    }
    case td_api::sendMessage::ID: {
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto& send = static_cast<const td_api::sendMessage&>(*request);
        respond_message(request_id, send.chat_id_,
                        send.input_message_content_ ? text_of(*send.input_message_content_) : "");
        break;
    }
    case td_api::close::ID:
        push(td_api::make_object<td_api::updateAuthorizationState>(
            td_api::make_object<td_api::authorizationStateClosing>()));
        push(td_api::make_object<td_api::updateAuthorizationState>(
            td_api::make_object<td_api::authorizationStateClosed>()));
        break;
    default:
        break;
    }
}

void ScriptedTdClient::drive() {
    if (!authorize_) return;
    std::this_thread::sleep_for(std::chrono::milliseconds{20});
    push(td_api::make_object<td_api::updateOption>("unix_time",
                                                   td_api::make_object<td_api::optionValueInteger>(unix_time_)));
    push(td_api::make_object<td_api::updateAuthorizationState>(td_api::make_object<td_api::authorizationStateReady>()));
    for (const auto chat : chats_) {
        auto value = td_api::make_object<td_api::chat>();
        value->id_ = chat;
        value->type_ = td_api::make_object<td_api::chatTypePrivate>();
        push(td_api::make_object<td_api::updateNewChat>(std::move(value)));
    }
    push(td_api::make_object<td_api::updateUser>(make_user(self_, false)));
    push(td_api::make_object<td_api::updateUser>(make_user(husband_, false)));
    for (const auto contact : contacts_)
        push(td_api::make_object<td_api::updateUser>(make_user(contact, true)));
    {
        std::unique_lock lock(mutex_);
        cv_.wait_for(lock, std::chrono::seconds{1}, [this] { return contacts_ready_ || stop_; });
        if (stop_) return;
    }
    for (const auto& step : steps_) {
        {
            std::unique_lock lock(mutex_);
            if (cv_.wait_for(lock, std::chrono::milliseconds{step.after_ms}, [this] { return stop_; })) return;
        }
        auto message = make_message(step.chat, step.sender, step.id, step.date, step.text);
        message->is_outgoing_ = step.sender == self_;
        push(td_api::make_object<td_api::updateNewMessage>(std::move(message)));
    }
}

aw::smlq_sfw::channel_tg::TdResponse ScriptedTdClient::receive(double timeout) {
    std::unique_lock lock(mutex_);
    if (inbox_.empty()) {
        cv_.wait_for(lock, std::chrono::duration<double>(std::min(timeout, 0.01)),
                     [this] { return !inbox_.empty() || stop_; });
        if (inbox_.empty()) return {};
    }
    auto response = std::move(inbox_.front());
    inbox_.pop_front();
    return response;
}

} // namespace e2e
