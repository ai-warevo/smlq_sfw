/** @file test_connection.cpp The connect windows and the proxy setup */

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/trace_id.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>
#include <fmt/core.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>

namespace td_api = td::td_api;
using aw::smlq_sfw::core::ConnectionState;
using aw::smlq_sfw::core::ErrorCode;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::TraceId;

namespace {

/* The fixture's names, as declarations: the lint forbids a using-directive and the header's namespace keeps them
   out of every other includer. */
using channel_tg_test::Fixture;
using channel_tg_test::husband_config;
using channel_tg_test::LogCapture;
using channel_tg_test::no_console;

/* A blocked network: TDLib reuses the authorised session from disk and reports `connecting` forever. The channel
   must turn that into a terminal, actionable failure — the operator action in the message — instead of a bot that
   looks alive and never answers, but only after giving a blip a chance to pass. The deadline reads the injected
   clock, so the tests advance it rather than sleeping. */
namespace {

/* One connect window passes with the socket still `connecting`: advance past the window and let the loop notice. */
void spend_a_window(Fixture& f, std::chrono::seconds window) {
    f.clock->advance(window);
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateConnecting>()));
    f.settle();
}

} // namespace

TEST_CASE("channel_tg: a socket that never reaches ready spends every window, then fails terminally",
          "[channel_tg][terminal][connection]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    config.connect_attempts = 3;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateConnecting>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    /* Not connected: the gauge that the container health check reads is 0 even though authorized is 1. */
    REQUIRE(f.telemetry->connection().back() == ConnectionState::connecting);

    /* One tick short of the first window: nothing fires. */
    f.clock->advance(std::chrono::seconds(4));
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateConnecting>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());

    /* Windows 1 and 2 expire: a blip gets more chances, nothing is terminal yet. */
    spend_a_window(f, std::chrono::seconds(2));
    REQUIRE(f.reported_errors().empty());
    spend_a_window(f, std::chrono::seconds(5));
    REQUIRE(f.reported_errors().empty());

    /* The third expiry is the last window: terminal, exactly once, naming the network, the remedy and the count. */
    spend_a_window(f, std::chrono::seconds(5));
    REQUIRE(f.wait_for_errors(1));
    f.settle();
    REQUIRE(f.reported_errors().size() == 1);
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_connection_fail);
    REQUIRE(f.reported_errors().at(0).message.contains("unreachable"));
    REQUIRE(f.reported_errors().at(0).message.contains("VPN"));
    REQUIRE(f.reported_errors().at(0).message.contains("3 attempts"));
    f.channel->stop().wait();
}

/* TDLib always names the state; one that carries none says nothing about the connection, and the channel must not
   dereference it — that would end the receive thread and the channel with it. */
TEST_CASE("channel_tg: updateConnectionState without a state is ignored", "[channel_tg][connection]") {
    LogCapture log;
    Fixture f;
    f.td->push_update(td_api::make_object<td_api::updateConnectionState>(nullptr));
    f.settle();

    REQUIRE_FALSE(log.line_containing(spdlog::level::debug, "updateConnectionState without a state").empty());
    /* Only what open() reported: the state the channel could not read changed nothing and armed no deadline. */
    REQUIRE(f.telemetry->connection() == std::vector<ConnectionState>{ConnectionState::connecting});
    REQUIRE(f.reported_errors().empty());

    /* The receive thread survived, so the next state is applied as usual. */
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.telemetry->connection().back() == ConnectionState::ready);
    f.channel->stop().wait();
}

TEST_CASE("channel_tg: reaching ready reports connected and cancels the connect deadline", "[channel_tg][connection]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    REQUIRE(f.telemetry->connection().back() == ConnectionState::ready);

    /* Long past the deadline: it was cancelled by `ready`, so still nothing. */
    f.clock->advance(std::chrono::seconds(60));
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    f.channel->stop().wait();
}

TEST_CASE("channel_tg: a socket that drops after ready gets the full budget again",
          "[channel_tg][terminal][connection]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    config.connect_attempts = 2;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());

    /* Spend one window while `connecting`, then recover: the count resets on ready. */
    spend_a_window(f, std::chrono::seconds(6));
    REQUIRE(f.reported_errors().empty());
    f.clock->advance(std::chrono::seconds(30));
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());

    /* The drop re-arms from now, not from start-up, with a fresh budget: 4 s in, nothing. */
    f.clock->advance(std::chrono::seconds(30));
    f.td->push_update(td_api::make_object<td_api::updateConnectionState>(
        td_api::make_object<td_api::connectionStateWaitingForNetwork>()));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    REQUIRE(f.telemetry->connection().back() == ConnectionState::waiting);

    /* Two full windows after the drop — the budget was reset, so the first one is survived. */
    spend_a_window(f, std::chrono::seconds(6));
    REQUIRE(f.reported_errors().empty());
    spend_a_window(f, std::chrono::seconds(5));
    REQUIRE(f.wait_for_errors(1));
    f.settle();
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_connection_fail);
    f.channel->stop().wait();
}

/* A healthy connection flips ready -> updating -> ready constantly (updating = connected, downloading the delta).
   Both are established: the gauge must stay 1 and the deadline must never arm, or every flip would make the
   container health check flicker and re-open the connect window. */
TEST_CASE("channel_tg: updating counts as connected and never re-arms the deadline", "[channel_tg][connection]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.td->push_update(
        td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
    f.settle();

    for (int i = 0; i < 3; ++i) {
        f.clock->advance(std::chrono::seconds(4));
        f.td->push_update(
            td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateUpdating>()));
        f.settle();
        REQUIRE(f.telemetry->connection().back() == ConnectionState::ready);

        f.clock->advance(std::chrono::seconds(4));
        f.td->push_update(
            td_api::make_object<td_api::updateConnectionState>(td_api::make_object<td_api::connectionStateReady>()));
        f.settle();
        REQUIRE(f.telemetry->connection().back() == ConnectionState::ready);
    }
    /* 24 s of flipping on a 5 s window: a re-arm on any flip would have fired by now. */
    REQUIRE(f.reported_errors().empty());
    f.channel->stop().wait();
}

/* Where Telegram is blocked, telegram.proxy carries a share link and TDLib routes through it. The link is the single
   source of truth: TDLib remembers the enabled proxy in its session directory, so a channel started without one must
   disable what an earlier link left behind. The secret never reaches the log in either case. */
constexpr const char* kProxyLink = "tg://proxy?server=127.0.0.1&port=1042&secret=dd00112233445566778899aabbccddeeff";

TEST_CASE("channel_tg: a configured proxy is added and enabled before auth starts", "[channel_tg][proxy]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.proxy = kProxyLink;
    Fixture f{config, no_console(), [](const std::string&) -> int { return 0; }, /*keep_start_traffic=*/true};
    REQUIRE(f.td->sent_function_ids() ==
            std::vector<std::int32_t>{td_api::addProxy::ID, td_api::getAuthorizationState::ID});
    bool checked = false;
    checked = f.td->with_request<td_api::addProxy>([](const td_api::addProxy& request) {
        REQUIRE(request.enable_);
        REQUIRE(request.proxy_->server_ == "127.0.0.1");
        REQUIRE(request.proxy_->port_ == 1042);
        REQUIRE(request.proxy_->type_->get_id() == td_api::proxyTypeMtproto::ID);
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
        const auto& type = static_cast<const td_api::proxyTypeMtproto&>(*request.proxy_->type_);
        REQUIRE(type.secret_ == "dd00112233445566778899aabbccddeeff");
        return true;
    });
    REQUIRE(checked);

    /* TDLib's answer confirms the route by proxy id; the log names the proxy, never its secret. */
    f.td->respond<td_api::addProxy>(td_api::make_object<td_api::addedProxy>(7, 0, true, "", nullptr));
    f.settle();
    REQUIRE(f.reported_errors().empty());
    REQUIRE_FALSE(log.line_containing("proxy enabled by TDLib id=7").empty());
    REQUIRE(log.line_containing("proxy enabled").contains("127.0.0.1:1042 (mtproto)"));
    for (const auto& line : log.lines())
        REQUIRE_FALSE(line.contains("dd00112233"));
}

TEST_CASE("channel_tg: without a proxy the channel disables whatever TDLib remembers", "[channel_tg][proxy]") {
    Fixture f{husband_config(), no_console(), [](const std::string&) -> int { return 0; }, /*keep_start_traffic=*/true};
    REQUIRE(f.td->sent_function_ids() ==
            std::vector<std::int32_t>{td_api::disableProxy::ID, td_api::getAuthorizationState::ID});
    f.td->respond<td_api::disableProxy>(td_api::make_object<td_api::ok>());
    f.settle();
    REQUIRE(f.reported_errors().empty());
}

TEST_CASE("channel_tg: a proxy TDLib rejects is terminal config_invalid and its secret is never logged",
          "[channel_tg][proxy][terminal][RULE-CONTENT-07][E2E-OBS-09]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.proxy = "tg://proxy?server=127.0.0.1&port=1042&secret=topsecret";
    Fixture f{config, no_console(), [](const std::string&) -> int { return 0; }, /*keep_start_traffic=*/true};
    f.td->respond<td_api::addProxy>(td_api::make_object<td_api::error>(400, "Wrong proxy secret"));
    REQUIRE(f.wait_for_errors(1));
    f.settle();
    REQUIRE(f.reported_errors().size() == 1);
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::config_invalid);
    REQUIRE(f.reported_errors().at(0).message.contains("telegram.proxy"));
    REQUIRE(f.reported_errors().at(0).message.contains("Wrong proxy secret"));
    REQUIRE(f.telemetry->auth().back() == false);
    f.channel->stop().wait();
    REQUIRE_FALSE(log.line_containing("addProxy rejected").empty());
    for (const auto& line : log.lines())
        REQUIRE_FALSE(line.contains("topsecret"));
}

TEST_CASE("channel_tg: a socket that never reaches ready behind a proxy blames the proxy, not a missing VPN",
          "[channel_tg][proxy][terminal]") {
    TelegramConfig config = husband_config();
    config.connect_timeout_sec = 5;
    config.connect_attempts = 1;
    config.proxy = "tg://socks?server=10.0.0.1&port=1080";
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    spend_a_window(f, std::chrono::seconds(5));
    REQUIRE(f.wait_for_errors(1));
    f.settle();
    const auto message = f.reported_errors().at(0).message;
    REQUIRE(message.contains("10.0.0.1:1080 (socks5)"));
    REQUIRE_FALSE(message.contains("VPN"));
    f.channel->stop().wait();
}

} // namespace
