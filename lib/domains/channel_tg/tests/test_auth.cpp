/** @file test_auth.cpp The login: authorization states, QR, phone, setTdlibParameters, the session key */

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"
#include "core/events/messaging.hpp"
#include "core/trace_id.hpp"
#include "smlq_sfw/build_info.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>
#include <fmt/core.h>

#include <chrono>
#include <memory>
#include <string>

namespace td_api = td::td_api;
namespace build = aw::smlq_sfw::build;
namespace core = aw::smlq_sfw::core;
namespace ctg = aw::smlq_sfw::channel_tg;
using aw::smlq_sfw::core::ErrorCode;
using aw::smlq_sfw::core::SendStatus;
using aw::smlq_sfw::core::TelegramConfig;
using aw::smlq_sfw::core::TraceId;
using aw::smlq_sfw::core::channel::OutgoingMessage;

namespace {

/* The fixture's names, as declarations: the lint forbids a using-directive and the header's namespace keeps them
   out of every other includer. */
using channel_tg_test::answer_from;
using channel_tg_test::Fixture;
using channel_tg_test::husband_config;
using channel_tg_test::kChat;
using channel_tg_test::kHusband;
using channel_tg_test::kServerTime;
using channel_tg_test::kWait;
using channel_tg_test::LogCapture;
using channel_tg_test::no_console;
using channel_tg_test::SecretAnswer;

TEST_CASE("channel_tg: authorization state transitions", "[channel_tg][auth][RULE-CHAT-08]") {
    TelegramConfig configured;
    configured.api_id = 12345; /* obviously fake: never the sample pair from Telegram's docs */
    configured.api_hash = "abcdef0123456789abcdef0123456789";
    Fixture f{configured};
    auto no_requests = [&]() { return f.td->sent_function_ids().empty(); };

    /* Every state is driven through the real receive loop; the fake client records exactly what TDLib would get. */
    SECTION("wait parameters sends setTdlibParameters with the configured credentials and the built version") {
        f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::setTdlibParameters::ID});
        REQUIRE(f.td->with_request<td_api::setTdlibParameters>([&](const td_api::setTdlibParameters& p) {
            return p.api_id_ == 12345 && p.api_hash_ == "abcdef0123456789abcdef0123456789" &&
                   p.database_directory_ == f.db_path.string() && p.use_message_database_ && !p.use_test_dc_ &&
                   p.application_version_ == build::kVersion;
        }));
    }
    SECTION("wait phone number without telegram.phone asks for a QR code, nothing else") {
        f.auth(td_api::make_object<td_api::authorizationStateWaitPhoneNumber>());
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::requestQrCodeAuthentication::ID});
    }
    SECTION("ready marks channel authorized and fetches own id and contacts") {
        f.auth(td_api::make_object<td_api::authorizationStateReady>());
        REQUIRE(f.telemetry->auth() == std::vector<bool>{true});
        REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::getMe::ID, td_api::getContacts::ID});
    }
    SECTION("closing and logging out send nothing") {
        f.auth(td_api::make_object<td_api::authorizationStateClosing>());
        f.auth(td_api::make_object<td_api::authorizationStateLoggingOut>());
        REQUIRE(no_requests());
        REQUIRE(f.telemetry->auth() == std::vector<bool>{false});
    }
    SECTION("a state this build cannot satisfy is terminal") {
        f.auth(td_api::make_object<td_api::authorizationStateWaitEmailAddress>(false, false));
        REQUIRE(no_requests());
        REQUIRE(f.reported_errors().size() == 1);
        REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
        /* No request is behind a terminal failure, and the event is still traceable: the channel draws the id. */
        REQUIRE(core::is_trace_id(f.reported_errors().at(0).trace_id));
    }
    SECTION("ready without a reported clock is terminal: messages could not be dated against anything") {
        /* TDLib sends unix_time with its first updates, so reaching ready without one means a TDLib this build
           cannot date messages against. Answering everything would answer the backlog; dropping everything would
           be a silent bot. Fail closed: one terminal error, no getMe, nothing accepted afterwards. */
        f.authorize_without_clock();
        REQUIRE(no_requests());
        REQUIRE(f.reported_errors().size() == 1);
        REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_connection_fail);
        auto m = f.make_msg(kChat, kHusband, "undatable");
        m->date_ = kServerTime;
        f.feed(std::move(m));
        REQUIRE(f.published().empty());
    }
    SECTION("null state ignored") {
        f.push_state(nullptr);
        f.settle();
        REQUIRE(no_requests());
    }
}

/* The QR link is network input on its way into another program's argument vector. The fake renderer counts calls:
   a well-formed link reaches it exactly once, every other link must be stopped before it. */
TEST_CASE("channel_tg: QR login link is validated before it reaches the renderer",
          "[channel_tg][auth][qr][RULE-CONTENT-07]") {
    int renderer_calls = 0;
    int renderer_rc = 0;
    std::string rendered_link;
    Fixture f{husband_config(), no_console(), [&](const std::string& link) {
                  ++renderer_calls;
                  rendered_link = link;
                  return renderer_rc;
              }};
    auto auth = [&](const std::string& link) {
        f.auth(td_api::make_object<td_api::authorizationStateWaitOtherDeviceConfirmation>(link));
    };

    SECTION("well-formed link is handed to the renderer verbatim, once") {
        auth("tg://login?token=abcDEF012_-xyz");
        REQUIRE(renderer_calls == 1);
        REQUIRE(rendered_link == "tg://login?token=abcDEF012_-xyz");
    }

    SECTION("renderer failure is reported, not fatal") {
        renderer_rc = 1;
        auth("tg://login?token=abc");
        REQUIRE(renderer_calls == 1);
    }

    /* Each payload is dangerous only inside a shell; the renderer must never see any of them. */
    SECTION("malformed and shell-injection links are rejected before the renderer") {
        std::filesystem::remove("/tmp/smlq_pwn"); /* a leftover from a manual repro must not fail the suite */
        for (const char* link : {
                 "tg://login?token=$(touch /tmp/smlq_pwn)",     /* command substitution */
                 "tg://login?token=x\";touch /tmp/smlq_pwn;\"", /* quote breakout */
                 "tg://login?token=`touch /tmp/smlq_pwn`",      /* backtick substitution */
                 "tg://login?token=",                           /* empty token */
                 "tg://login?token=abc def",                    /* whitespace */
                 "tg://login?token=abc\nrm -rf /",              /* newline */
                 "tg://login?token=abc&user=x",                 /* extra query parameter */
                 "tg://login?token=abc/../..",                  /* path syntax */
                 "https://login?token=abc",                     /* wrong scheme */
                 "tg://login/?token=abc",                       /* wrong authority */
             }) {
            auth(link);
            INFO("link under test: " << link);
            CHECK(renderer_calls == 0);
        }
        REQUIRE(!std::filesystem::exists("/tmp/smlq_pwn"));
    }
}

/* The QR link is a bearer credential: whichever signed-in account opens it first owns the session. The renderer is
   the operator's channel (QR on the terminal, the plain link on stderr as its fallback); the log must only say that
   a QR is ready — never carry the token, which would persist it in the log file and in log shipping. */
TEST_CASE("channel_tg: the QR login link never reaches the log", "[channel_tg][auth][qr][secrets][RULE-CONTENT-07]") {
    LogCapture log;
    int renderer_rc = 0;
    Fixture f{husband_config(), no_console(), [&](const std::string&) -> int { return renderer_rc; }};
    const std::string token = "s3cr3tToken0123456789_-";

    SECTION("rendered QR") {
        f.auth(td_api::make_object<td_api::authorizationStateWaitOtherDeviceConfirmation>("tg://login?token=" + token));
        REQUIRE_FALSE(log.line_containing("QR ready").empty());
    }

    SECTION("renderer failure prints the link to stderr, not to the log") {
        renderer_rc = 1;
        f.auth(td_api::make_object<td_api::authorizationStateWaitOtherDeviceConfirmation>("tg://login?token=" + token));
        REQUIRE_FALSE(log.line_containing("QR renderer failed").empty());
    }

    REQUIRE(log.line_containing("QR ready").contains("Settings → Devices → Link Desktop Device"));
    for (const auto& line : log.lines()) {
        INFO("line: " << line);
        REQUIRE_FALSE(line.contains(token));
        REQUIRE_FALSE(line.contains("tg://login"));
    }
}

/* The login by code. The configured number goes where the QR request would go, and from there TDLib drives the
 * states: the code and the 2FA password are asked for through the input provider and sent as typed. Each login
 * request is answered the way TDLib answers it, so the success path is proved to leave the state machine alone. */
TEST_CASE("channel_tg: a configured phone number logs in by code and 2FA through the provider",
          "[channel_tg][auth][phone]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.phone = "+15551234567";
    Fixture f{config, [](ctg::AuthCredential kind, std::stop_token) -> SecretAnswer {
                  return answer_from(kind == ctg::AuthCredential::code ? "12345" : "two words");
              }};

    f.auth(td_api::make_object<td_api::authorizationStateWaitPhoneNumber>());
    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::setAuthenticationPhoneNumber::ID});
    REQUIRE(f.td->with_request<td_api::setAuthenticationPhoneNumber>([](const td_api::setAuthenticationPhoneNumber& r) {
        return r.phone_number_ == "+15551234567" && r.settings_ != nullptr && !r.settings_->allow_flash_call_ &&
               !r.settings_->is_current_phone_number_;
    }));
    f.td->respond<td_api::setAuthenticationPhoneNumber>(td_api::make_object<td_api::ok>());

    f.push_state(td_api::make_object<td_api::authorizationStateWaitCode>());
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationCode::ID, kWait));
    f.td->respond<td_api::checkAuthenticationCode>(td_api::make_object<td_api::ok>());

    f.push_state(td_api::make_object<td_api::authorizationStateWaitPassword>());
    REQUIRE(f.td->wait_for_function(td_api::checkAuthenticationPassword::ID, kWait));
    f.td->respond<td_api::checkAuthenticationPassword>(td_api::make_object<td_api::ok>());

    f.auth(td_api::make_object<td_api::authorizationStateReady>());

    REQUIRE(f.td->sent_function_ids() == std::vector<std::int32_t>{td_api::setAuthenticationPhoneNumber::ID,
                                                                   td_api::checkAuthenticationCode::ID,
                                                                   td_api::checkAuthenticationPassword::ID,
                                                                   td_api::getMe::ID, td_api::getContacts::ID});
    REQUIRE(f.td->with_request<td_api::checkAuthenticationCode>(
        [](const td_api::checkAuthenticationCode& r) { return r.code_ == "12345"; }));
    REQUIRE(f.td->with_request<td_api::checkAuthenticationPassword>(
        [](const td_api::checkAuthenticationPassword& r) { return r.password_ == "two words"; }));
    REQUIRE(f.telemetry->auth() == std::vector<bool>{true});
    REQUIRE(f.reported_errors().empty());
    /* The number is a secret like api_hash: the log says which login this is, never to whom. */
    REQUIRE_FALSE(log.line_containing(spdlog::level::info, "logging in with telegram.phone").empty());
    for (const auto& line : log.lines()) {
        INFO("line: " << line);
        REQUIRE_FALSE(line.contains("15551234567"));
    }
    std::scoped_lock lock(f.mutex);
    REQUIRE(f.asked == std::vector<ctg::AuthCredential>{ctg::AuthCredential::code, ctg::AuthCredential::password});
}

/* The choice is the setting, not what goes wrong: a number Telegram will not take is terminal with the operator
 * action, and no QR is requested behind the operator's back — in a container log nobody could scan it. */
TEST_CASE("channel_tg: a phone number Telegram rejects is terminal, names telegram.phone and never echoes the number",
          "[channel_tg][auth][phone][terminal][RULE-CONTENT-07]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.phone = "+15551234567";
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateWaitPhoneNumber>());
    f.td->respond<td_api::setAuthenticationPhoneNumber>(
        td_api::make_object<td_api::error>(400, "PHONE_NUMBER_INVALID"));
    REQUIRE(f.wait_for_errors(1));
    const auto err = f.reported_errors().at(0);
    REQUIRE(err.code == ErrorCode::channel_auth_fail);
    REQUIRE(err.message.contains("PHONE_NUMBER_INVALID"));
    REQUIRE(err.message.contains("telegram.phone"));
    f.settle();
    REQUIRE(f.count_sent(td_api::setAuthenticationPhoneNumber::ID) == 1);
    REQUIRE(f.count_sent(td_api::requestQrCodeAuthentication::ID) == 0);
    for (const auto& line : log.lines()) {
        INFO("line: " << line);
        REQUIRE_FALSE(line.contains("15551234567"));
    }
}

/* Every outbound refusal carries the trace, the chat and a stable code: the publisher of a command has no
   return value to read, so this line is the only answer it gets. Unauthorized is channel_auth_fail, distinct
   from a refused send (channel_send_fail) and from a limiter drop (channel_rate_limit). */
TEST_CASE("channel_tg: a command to an unauthorized channel is rejected with its trace and code",
          "[channel_tg][send][log][RULE-CONTENT-04]") {
    LogCapture logs;
    Fixture f;
    REQUIRE(f.telemetry->auth().empty());

    OutgoingMessage m;
    m.chat_id = kChat;
    m.text = "x";
    f.send(std::move(m), "feedfacefeedface");
    const auto line = logs.line_containing("send rejected");
    REQUIRE(line.contains("trace_id=feedfacefeedface"));
    REQUIRE(line.contains(fmt::format("chat_id={}", kChat)));
    REQUIRE(line.contains("error_code=100 (channel_auth_fail)"));

    f.send_typing(kChat, "cafef00dcafef00d");
    const auto typing = logs.line_containing("send_typing rejected");
    REQUIRE(typing.contains("trace_id=cafef00dcafef00d"));
    REQUIRE(typing.contains(fmt::format("chat_id={}", kChat)));
    REQUIRE(typing.contains("error_code=100 (channel_auth_fail)"));

    REQUIRE(f.td->sent_function_ids().empty());
    REQUIRE(f.telemetry->sent() == std::vector<SendStatus>{SendStatus::dropped});
}

TEST_CASE("channel_tg: a rejected setTdlibParameters is terminal", "[channel_tg][auth][terminal]") {
    Fixture f;
    f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
    f.td->respond<td_api::setTdlibParameters>(td_api::make_object<td_api::error>(
        400, "Valid api_id must be provided. Can be obtained at https://my.telegram.org"));
    REQUIRE(f.wait_for_errors(1));
    REQUIRE(f.reported_errors().at(0).code == ErrorCode::channel_auth_fail);
    REQUIRE_FALSE(
        f.reported_errors().at(0).message.contains("tdlib_db_key")); /* the credentials remedy, not the key's */
    f.settle();
    /* The parameters come from config.json: sending them again could only fail the same way. */
    REQUIRE(f.count_sent(td_api::setTdlibParameters::ID) == 1);
    REQUIRE(f.telemetry->auth() == std::vector<bool>{false});
}

/* The session database key: hex in config.json, bytes to TDLib, never a log line. TDLib stretches a key with two
   PBKDF2 rounds only, so the README asks for `openssl rand -hex 32`. */
constexpr const char* kDbKeyHex = "0a1b2c3d4e5f60718293a4b5c6d7e8f9";
constexpr std::string_view kDbKeyBytes = "\x0a\x1b\x2c\x3d\x4e\x5f\x60\x71\x82\x93\xa4\xb5\xc6\xd7\xe8\xf9";

TEST_CASE("channel_tg: a configured tdlib_db_key reaches setTdlibParameters as bytes and never the log",
          "[channel_tg][auth][dbkey][RULE-CONTENT-07]") {
    LogCapture log;
    TelegramConfig config = husband_config();
    config.tdlib_db_key = kDbKeyHex;
    Fixture f{config};
    f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
    REQUIRE(f.td->with_request<td_api::setTdlibParameters>(
        [](const td_api::setTdlibParameters& p) { return p.database_encryption_key_ == kDbKeyBytes; }));
    REQUIRE_FALSE(log.line_containing("tdlib session database encrypted (16-byte key)").empty());
    for (const auto& line : log.lines())
        REQUIRE_FALSE(line.contains(kDbKeyHex));
}

TEST_CASE("channel_tg: without tdlib_db_key the session goes to TDLib unencrypted and the start says so",
          "[channel_tg][auth][dbkey]") {
    LogCapture log;
    Fixture f;
    f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
    REQUIRE(f.td->with_request<td_api::setTdlibParameters>(
        [](const td_api::setTdlibParameters& p) { return p.database_encryption_key_.empty(); }));
    const auto line = log.line_containing(spdlog::level::warn, "telegram.tdlib_db_key is empty");
    INFO(line);
    REQUIRE(line.contains(f.db_path.string()));
}

/* TDLib never re-keys a session: one made under another key (or none, which is TDLib's published default key)
   answers setTdlibParameters with 401, and the operator has to be told what to do about it. */
TEST_CASE("channel_tg: a session made under another key is terminal and names the migration",
          "[channel_tg][auth][dbkey]") {
    Fixture f;
    f.auth(td_api::make_object<td_api::authorizationStateWaitTdlibParameters>());
    f.td->respond<td_api::setTdlibParameters>(td_api::make_object<td_api::error>(401, "Wrong database encryption key"));
    REQUIRE(f.wait_for_errors(1));
    const auto err = f.reported_errors().at(0);
    REQUIRE(err.code == ErrorCode::channel_auth_fail);
    REQUIRE(err.message.contains("Wrong database encryption key"));
    REQUIRE(err.message.contains("telegram.tdlib_db_key"));
    REQUIRE(err.message.contains(f.db_path.string()));
    REQUIRE(err.message.contains("move the directory aside"));
}

/* An update this build does not handle is logged by its type name, so an operator can decide whether it should be
   — and by nothing else: the body of an unknown update is not reviewed for the secrets RULE-CONTENT-07 names. */
TEST_CASE("channel_tg: an unhandled update is logged by type name, never by body", "[channel_tg][updates]") {
    LogCapture logs;
    Fixture f{husband_config()};
    f.auth(td_api::make_object<td_api::authorizationStateReady>());
    f.td->push_update(td_api::make_object<td_api::updateChatReadOutbox>(1234567, 987654321));
    f.settle();

    const auto line = logs.line_containing(spdlog::level::debug, "unhandled update");
    REQUIRE_FALSE(line.empty());
    REQUIRE(line.contains("unhandled update updateChatReadOutbox"));
    /* Neither field of the body — chat id nor message id — is on the line. */
    REQUIRE_FALSE(line.contains("1234567"));
    REQUIRE_FALSE(line.contains("987654321"));
}

} // namespace
