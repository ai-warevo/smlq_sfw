/** @file access_test.cpp the access rules: E2E-ACCESS-01..08 over the real channel and fake TDLib client */

#include "channel_rig.hpp"

#include <catch2/catch_test_macros.hpp>
#include <sqlite3.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace {

std::int64_t count_rows(const std::string& path, const std::string& sql) {
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READONLY, nullptr) == SQLITE_OK);
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> guard{db, &sqlite3_close};
    sqlite3_stmt* statement = nullptr;
    REQUIRE(sqlite3_prepare_v2(db, sql.c_str(), -1, &statement, nullptr) == SQLITE_OK);
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> query{statement, &sqlite3_finalize};
    REQUIRE(sqlite3_step(statement) == SQLITE_ROW);
    return sqlite3_column_int64(statement, 0);
}

std::int64_t rows_for(const e2e::E2eChannel& channel, std::int64_t chat, std::int64_t message) {
    return count_rows(channel.db_path(), "SELECT COUNT(*) FROM conversation_messages WHERE chat_id=" +
                                             std::to_string(chat) + " AND message_id=" + std::to_string(message));
}

bool has_line(e2e::E2eChannel& channel, spdlog::level::level_enum level, std::string_view text) {
    return !channel.log().line_containing(level, text).empty();
}

std::size_t sends(e2e::E2eChannel& channel) {
    return channel.td()->count_where<td_api::sendMessage>([](const td_api::sendMessage&) { return true; });
}

} // namespace

TEST_CASE("E2E-ACCESS-01 — The husband is admitted from construction, before any getContacts answer",
          "[e2e][E2E-ACCESS-01]") {
    e2e::ChannelOptions options;
    options.answer_contacts = false;
    e2e::E2eChannel channel{options};
    const double accepted = channel.metric("tg_messages_received_total", "{status=\"accepted\"}");
    const double filtered = channel.metric("tg_messages_received_total", "{status=\"filtered\"}");

    channel.inject(e2e::E2eChannel::message(e2e::kChat, e2e::kHusband, "hi", 1201));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, e2e::kContact, "hey", 1202));

    CHECK(channel.metric("tg_messages_received_total", "{status=\"accepted\"}") == accepted + 1);
    CHECK(channel.metric("tg_messages_received_total", "{status=\"filtered\"}") == filtered + 1);
    CHECK(rows_for(channel, e2e::kChat, 1201) == 1);
    CHECK(rows_for(channel, e2e::kChat, 1202) == 0);
    bool husband_dropped = false;
    for (const auto& line : channel.log().lines()) {
        if (line.contains("sender not allowed") && line.contains("sender=1000")) husband_dropped = true;
    }
    CHECK_FALSE(husband_dropped);
    CHECK(has_line(channel, spdlog::level::debug, "sender=301"));
    CHECK(sends(channel) == 0);
}

TEST_CASE("E2E-ACCESS-02 — husband_user_id = 0 pins nobody", "[e2e][E2E-ACCESS-02]") {
    e2e::ChannelOptions options;
    options.husband = 0;
    options.contacts = {};
    e2e::E2eChannel channel{options};
    const double accepted = channel.metric("tg_messages_received_total", "{status=\"accepted\"}");
    const double filtered = channel.metric("tg_messages_received_total", "{status=\"filtered\"}");

    channel.inject(e2e::E2eChannel::message(e2e::kChat, 0, "nobody", 1203));

    CHECK(channel.metric("tg_messages_received_total", "{status=\"filtered\"}") == filtered + 1);
    CHECK(channel.metric("tg_messages_received_total", "{status=\"accepted\"}") == accepted);
    CHECK(rows_for(channel, e2e::kChat, 1203) == 0);
    CHECK(has_line(channel, spdlog::level::debug, "sender=0"));
    CHECK(sends(channel) == 0);
}

TEST_CASE("E2E-ACCESS-03 — Default deny, and the drop line it writes", "[e2e][E2E-ACCESS-03]") {
    e2e::E2eChannel channel;
    channel.know_chat(404, td_api::make_object<td_api::chatTypePrivate>());
    channel.know_user(999);
    const double accepted = channel.metric("tg_messages_received_total", "{status=\"accepted\"}");
    const double filtered = channel.metric("tg_messages_received_total", "{status=\"filtered\"}");

    channel.inject(e2e::E2eChannel::message(404, 999, "stranger", 1204));

    CHECK(has_line(channel, spdlog::level::debug, "sender=999"));
    CHECK(channel.metric("tg_messages_received_total", "{status=\"filtered\"}") == filtered + 1);
    CHECK(channel.metric("tg_messages_received_total", "{status=\"accepted\"}") == accepted);
    CHECK(rows_for(channel, 404, 1204) == 0);
    CHECK(sends(channel) == 0);
    CHECK(channel.td()->count_where<td_api::sendChatAction>(
              [](const td_api::sendChatAction& action) { return action.chat_id_ == 404; }) == 0);
}

TEST_CASE("E2E-ACCESS-04 — A getContacts answer rebuilds the allowlist from scratch", "[e2e][E2E-ACCESS-04]") {
    e2e::ChannelOptions options;
    options.contacts = {301, 302};
    e2e::E2eChannel channel{options};
    const auto contacts_before =
        channel.td()->count_where<td_api::getContacts>([](const td_api::getContacts&) { return true; });
    channel.ready_again();
    channel.respond_self();
    REQUIRE(channel.td()->wait_for_function(td_api::getContacts::ID, std::chrono::seconds{2}, contacts_before + 1));
    channel.answer_contacts({301});
    const double accepted = channel.metric("tg_messages_received_total", "{status=\"accepted\"}");
    const double filtered = channel.metric("tg_messages_received_total", "{status=\"filtered\"}");

    channel.inject(e2e::E2eChannel::message(e2e::kChat, 301, "a", 1205));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 302, "b", 1206));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, e2e::kHusband, "c", 1207));

    CHECK(channel.metric("tg_messages_received_total", "{status=\"accepted\"}") == accepted + 2);
    CHECK(channel.metric("tg_messages_received_total", "{status=\"filtered\"}") == filtered + 1);
    CHECK(has_line(channel, spdlog::level::debug, "sender=302"));
    CHECK(rows_for(channel, e2e::kChat, 1205) == 1);
    CHECK(rows_for(channel, e2e::kChat, 1206) == 0);
    CHECK(rows_for(channel, e2e::kChat, 1207) == 1);
    CHECK(sends(channel) == 0);
}

TEST_CASE("E2E-ACCESS-05 — The allowlist follows updateUser, and the husband is pinned", "[e2e][E2E-ACCESS-05]") {
    e2e::ChannelOptions options;
    options.contacts = {302};
    e2e::E2eChannel channel{options};
    channel.contact_change(301, true);
    channel.contact_change(302, false);
    channel.contact_change(1000, false);
    const double accepted = channel.metric("tg_messages_received_total", "{status=\"accepted\"}");
    const double filtered = channel.metric("tg_messages_received_total", "{status=\"filtered\"}");

    channel.inject(e2e::E2eChannel::message(e2e::kChat, 301, "a", 1208));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 302, "b", 1209));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "c", 1210));

    bool added_301 = false;
    bool removed_302 = false;
    bool removed_1000 = false;
    for (const auto& line : channel.log().lines()) {
        if (line.contains("contact added") && line.contains("user=301")) added_301 = true;
        if (line.contains("contact removed") && line.contains("user=302")) removed_302 = true;
        if (line.contains("contact removed") && line.contains("user=1000")) removed_1000 = true;
    }
    CHECK(added_301);
    CHECK(removed_302);
    CHECK_FALSE(removed_1000);
    CHECK(channel.metric("tg_messages_received_total", "{status=\"accepted\"}") == accepted + 2);
    CHECK(channel.metric("tg_messages_received_total", "{status=\"filtered\"}") == filtered + 1);
    CHECK(rows_for(channel, e2e::kChat, 1208) == 1);
    CHECK(rows_for(channel, e2e::kChat, 1209) == 0);
    CHECK(rows_for(channel, e2e::kChat, 1210) == 1);
}

TEST_CASE("E2E-ACCESS-06 — A failed getContacts leaves the filter closed and is retried on the injected clock",
          "[e2e][E2E-ACCESS-06]") {
    e2e::ChannelOptions options;
    options.answer_contacts = false;
    e2e::E2eChannel channel{options};
    channel.reject_contacts(500, "contacts failed");
    const double accepted = channel.metric("tg_messages_received_total", "{status=\"accepted\"}");
    const double filtered = channel.metric("tg_messages_received_total", "{status=\"filtered\"}");

    channel.inject(e2e::E2eChannel::message(e2e::kChat, 301, "a", 1211));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "b", 1212));

    const auto before = channel.td()->count_where<td_api::getContacts>([](const td_api::getContacts&) { return true; });
    auto answered = before;
    for (const auto advance : {2, 4, 8, 16, 32, 64}) {
        channel.clock()->advance(std::chrono::seconds{advance});
        channel.push_auth_state(nullptr);
        const auto requests =
            channel.td()->count_where<td_api::getContacts>([](const td_api::getContacts&) { return true; });
        if (requests > answered) {
            channel.reject_contacts(500, "contacts failed");
            answered = requests;
        }
    }
    const auto after = channel.td()->count_where<td_api::getContacts>([](const td_api::getContacts&) { return true; });
    CHECK(after >= before + 6);
    CHECK(channel.metric("tg_messages_received_total", "{status=\"accepted\"}") == accepted + 1);
    CHECK(channel.metric("tg_messages_received_total", "{status=\"filtered\"}") == filtered + 1);
    CHECK(has_line(channel, spdlog::level::debug, "sender=301"));
    CHECK(rows_for(channel, e2e::kChat, 1212) == 1);
    CHECK(rows_for(channel, e2e::kChat, 1211) == 0);
}

TEST_CASE("E2E-ACCESS-07 — A rejected code or 2FA password is asked again, at most auth_max_attempts times",
          "[e2e][E2E-ACCESS-07]") {
    auto asked = std::make_shared<std::atomic<int>>(0);
    e2e::ChannelOptions options;
    options.auto_ready = false;
    options.config.auth_max_attempts = 2;
    options.auth_input = [asked](e2e::ctg::AuthCredential,
                                 std::stop_token) -> std::optional<aw::smlq_sfw::platform::SecretString> {
        asked->fetch_add(1);
        return aw::smlq_sfw::platform::SecretString{std::string_view{"12345"}};
    };
    e2e::E2eChannel channel{options};
    channel.push_auth_state(td_api::make_object<td_api::authorizationStateWaitCode>());
    for (int attempt = 1; attempt <= 2; ++attempt) {
        REQUIRE(channel.td()->wait_for_function(td_api::checkAuthenticationCode::ID, std::chrono::seconds{2},
                                                static_cast<std::size_t>(attempt)));
        channel.td()->respond<td_api::checkAuthenticationCode>(
            td_api::make_object<td_api::error>(400, "PHONE_CODE_INVALID"));
        channel.settle();
    }
    REQUIRE(e2e::wait_until([&] { return !channel.errors().empty(); }));
    CHECK(asked->load() == 2);
    CHECK(channel.errors().at(0).code == e2e::core::ErrorCode::channel_auth_fail);
    CHECK(channel.published().empty());
    CHECK(channel.metric("tg_messages_received_total", "{status=\"accepted\"}") == 0);
}

TEST_CASE("E2E-ACCESS-08 — An expired code is terminal, not asked again", "[e2e][E2E-ACCESS-08]") {
    auto asked = std::make_shared<std::atomic<int>>(0);
    e2e::ChannelOptions options;
    options.auto_ready = false;
    options.config.auth_max_attempts = 3;
    options.auth_input = [asked](e2e::ctg::AuthCredential,
                                 std::stop_token) -> std::optional<aw::smlq_sfw::platform::SecretString> {
        asked->fetch_add(1);
        return aw::smlq_sfw::platform::SecretString{std::string_view{"12345"}};
    };
    e2e::E2eChannel channel{options};
    channel.push_auth_state(td_api::make_object<td_api::authorizationStateWaitCode>());
    REQUIRE(channel.td()->wait_for_function(td_api::checkAuthenticationCode::ID, std::chrono::seconds{2}));
    channel.td()->respond<td_api::checkAuthenticationCode>(
        td_api::make_object<td_api::error>(400, "PHONE_CODE_EXPIRED"));
    channel.settle();
    REQUIRE(e2e::wait_until([&] { return !channel.errors().empty(); }));
    CHECK(asked->load() == 1);
    CHECK(channel.td()->count_where<td_api::checkAuthenticationCode>(
              [](const td_api::checkAuthenticationCode&) { return true; }) == 1);
    CHECK(channel.errors().at(0).code == e2e::core::ErrorCode::channel_auth_fail);
    CHECK(channel.metric("tg_messages_received_total", "{status=\"accepted\"}") == 0);
}
