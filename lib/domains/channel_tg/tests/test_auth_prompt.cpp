/** @file test_auth_prompt.cpp The prompt thread: asking, retrying, failing closed, stopping mid-prompt */

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/trace_id.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>
#include <fmt/core.h>

#include <chrono>
#include <memory>
#include <string>

namespace td_api = td::td_api;
namespace ctg = aw::smlq_sfw::channel_tg;
using aw::smlq_sfw::core::ErrorCode;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::TraceId;

namespace {

/* The fixture's names, as declarations: the lint forbids a using-directive and the header's namespace keeps them
   out of every other includer. */
using channel_tg_test::answer_from;
using channel_tg_test::Fixture;
using channel_tg_test::kWait;
using channel_tg_test::no_console;
using channel_tg_test::SecretAnswer;

namespace plat = aw::smlq_sfw::platform;

/* The compile-time half of the log barrier: a secret has no formatter, so handing one to a log call cannot compile.
   fmt offers the trait as a type here (no `_v` alias), so the value is spelled out. */
static_assert(!fmt::is_formattable<plat::SecretString>::value, "a secret cannot be formatted into a log record");

TEST_CASE("channel_tg: WaitCode asks the provider and sends checkAuthenticationCode", "[channel_tg][auth][prompt]") {
    Fixture f{TelegramConfig{},
              [](ctg::AuthCredential, std::stop_token) -> SecretAnswer { return answer_from("12345"); }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitCode>());

    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationCode::ID, kWait));
    REQUIRE(f.td->with_request<td_api::checkAuthenticationCode>(
        [](const td_api::checkAuthenticationCode& r) { return r.code_ == "12345"; }));
    std::scoped_lock lock(f.mutex);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::code});
}

TEST_CASE("channel_tg: WaitPassword sends the whole line, spaces included", "[channel_tg][auth][prompt]") {
    Fixture f{TelegramConfig{},
              [](ctg::AuthCredential, std::stop_token) -> SecretAnswer { return answer_from("two words and more"); }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());

    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait));
    REQUIRE(f.td->with_request<td_api::checkAuthenticationPassword>(
        [](const td_api::checkAuthenticationPassword& r) { return r.password_ == "two words and more"; }));
    std::scoped_lock lock(f.mutex);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::password});
}

TEST_CASE("channel_tg: unavailable credential input is a terminal auth failure", "[channel_tg][auth][prompt]") {
    Fixture f{TelegramConfig{}, no_console()};
    f.authorize();
    f.td->clear_sent();
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());

    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    REQUIRE_FALSE(f.reported_errors().at(0).message.empty());
    REQUIRE(f.td->sent_function_ids().empty());
    f.channel->stop().wait();
    /* Authorized by the Ready state, de-authorized by the failed prompt, reported again by the loop's exit. */
    REQUIRE(f.telemetry->auth() == std::vector<bool>{true, false, false});
}

TEST_CASE("channel_tg: a throwing provider fails closed instead of terminating", "[channel_tg][auth][prompt]") {
    Fixture f{TelegramConfig{}, [](ctg::AuthCredential, std::stop_token) -> SecretAnswer {
                  throw std::runtime_error("console exploded");
              }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitCode>());

    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    REQUIRE(f.td->sent_function_ids().empty());
}

/* TDLib answers a wrong credential with an error and stays in the state; only the channel's re-prompt keeps login
   moving. The fake answers the oldest unanswered request, so each round is one respond() call. */
TEST_CASE("channel_tg: a rejected password is asked again until it is accepted",
          "[channel_tg][auth][prompt][RULE-ACCESS-07]") {
    int entries = 0;
    Fixture f{TelegramConfig{}, [&entries](ctg::AuthCredential, std::stop_token) -> SecretAnswer {
                  return answer_from(++entries == 1 ? "wrong" : "right");
              }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait));
    f.td->respond<td_api::checkAuthenticationPassword>(
        td_api::make_object<td_api::error>(400, "PASSWORD_HASH_INVALID"));
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait, 2));
    f.td->respond<td_api::checkAuthenticationPassword>(td_api::make_object<td_api::ok>());
    f.auth(td_api::make_object<td_api::authorizationStateReady>());

    REQUIRE(f.telemetry->auth() == std::vector<bool>{true});
    REQUIRE(f.reported_errors().empty());
    REQUIRE(f.td->with_request<td_api::checkAuthenticationPassword>(
        [](const td_api::checkAuthenticationPassword& r) { return r.password_ == "wrong"; }));
    std::scoped_lock lock(f.mutex);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::password, ctg::AuthCredential::password});
}

TEST_CASE("channel_tg: the attempt limit ends the session", "[channel_tg][auth][prompt][terminal][RULE-ACCESS-07]") {
    TelegramConfig config;
    config.auth_max_attempts = 2;
    Fixture f{config, [](ctg::AuthCredential, std::stop_token) -> SecretAnswer { return answer_from("wrong"); }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());
    for (int attempt = 1; attempt <= 2; ++attempt) {
        REQUIRE(
            f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait, static_cast<std::size_t>(attempt)));
        f.td->respond<td_api::checkAuthenticationPassword>(
            td_api::make_object<td_api::error>(400, "PASSWORD_HASH_INVALID"));
    }

    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    f.settle();
    REQUIRE(f.count_sent(td_api::checkAuthenticationPassword::ID) == 2);
    REQUIRE_FALSE(f.wait_for_asked(3, std::chrono::milliseconds{100})); /* nothing is asked after the limit */
}

/* Only a mistyped credential is worth another entry: the same code would be rejected again, so the operator
   restarts for a new one instead of a prompt that cannot succeed. */
TEST_CASE("channel_tg: an expired code is terminal, not asked again",
          "[channel_tg][auth][prompt][terminal][RULE-ACCESS-07]") {
    Fixture f{TelegramConfig{},
              [](ctg::AuthCredential, std::stop_token) -> SecretAnswer { return answer_from("12345"); }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitCode>());
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationCode::ID, kWait));
    f.td->respond<td_api::checkAuthenticationCode>(td_api::make_object<td_api::error>(400, "PHONE_CODE_EXPIRED"));

    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    f.settle();
    REQUIRE(f.count_sent(td_api::checkAuthenticationCode::ID) == 1);
    REQUIRE_FALSE(f.wait_for_asked(2, std::chrono::milliseconds{100}));
}

namespace {

/* A provider that never answers until stop is requested: the same shape as a console with nobody typing. */
struct BlockingProvider {
    std::mutex m;
    std::condition_variable cv;
    bool stop_seen = false;

    SecretAnswer operator()(ctg::AuthCredential, std::stop_token stop) {
        /* request_stop() runs the callback synchronously on the stopping thread, which is blocked in join(). */
        std::stop_callback on_stop(stop, [this]() {
            {
                std::scoped_lock lock(m);
                stop_seen = true;
            }
            cv.notify_all();
        });
        std::unique_lock lock(m);
        cv.wait(lock, [this]() { return stop_seen; });
        return std::nullopt;
    }
};

} // namespace

TEST_CASE("channel_tg: stop() during a pending prompt is bounded and not an error", "[channel_tg][auth][prompt]") {
    BlockingProvider provider;
    Fixture f{TelegramConfig{}, [&provider](ctg::AuthCredential k, std::stop_token s) { return provider(k, s); }};
    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());
    REQUIRE(f.wait_for_asked(1)); /* the provider is now blocked */

    const auto started = std::chrono::steady_clock::now();
    f.channel->stop().wait();
    const auto elapsed = std::chrono::steady_clock::now() - started;

    REQUIRE(elapsed < kWait);
    REQUIRE(provider.stop_seen);
    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::close::ID});
    REQUIRE(f.reported_errors().empty()); /* voluntary shutdown: no terminal event */
}

} // namespace
