/** @file inbound_filter_test.cpp the inbound filter: E2E-CHAT-02..13 over the real channel and fake TDLib client */

#include "channel_rig.hpp"

#include <catch2/catch_test_macros.hpp>
#include <sqlite3.h>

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

std::int64_t rows_for(e2e::E2eChannel& channel, std::int64_t chat, std::int64_t message) {
    return count_rows(channel.db_path(), "SELECT COUNT(*) FROM conversation_messages WHERE chat_id=" +
                                             std::to_string(chat) + " AND message_id=" + std::to_string(message));
}

td_api::object_ptr<td_api::message> content_message(std::int64_t chat, std::int64_t sender, std::int64_t id,
                                                    std::int32_t date,
                                                    td_api::object_ptr<td_api::MessageContent> content) {
    auto message = e2e::E2eChannel::message(chat, sender, "", id, date);
    message->content_ = std::move(content);
    return message;
}

td_api::object_ptr<td_api::message> voice_message(std::int64_t chat, std::int64_t sender, std::int64_t id,
                                                  std::uint64_t size, std::int32_t duration) {
    auto file = td_api::make_object<td_api::file>();
    file->id_ = static_cast<std::int32_t>(900 + id);
    file->size_ = static_cast<std::int64_t>(size);
    file->expected_size_ = file->size_;
    file->remote_ = td_api::make_object<td_api::remoteFile>(fmt::format("remote-{}", id), fmt::format("unique-{}", id),
                                                            false, true, static_cast<std::int64_t>(size));
    auto voice = td_api::make_object<td_api::voiceNote>();
    voice->duration_ = duration;
    voice->mime_type_ = "audio/ogg";
    voice->voice_ = std::move(file);
    auto content = td_api::make_object<td_api::messageVoiceNote>();
    content->voice_note_ = std::move(voice);
    content->caption_ = td_api::make_object<td_api::formattedText>();
    return content_message(chat, sender, id, e2e::kServerTime, std::move(content));
}

std::int64_t logs_with(e2e::E2eChannel& channel, spdlog::level::level_enum level, std::string_view text) {
    std::int64_t count = 0;
    for (const auto& line : channel.log().lines())
        if (line.starts_with(fmt::format("[{}] ", spdlog::level::to_string_view(level))) && line.contains(text))
            ++count;
    return count;
}

} // namespace

TEST_CASE("E2E-CHAT-02 — Chat and sender kinds come from TDLib, never from the id", "[e2e][E2E-CHAT-02]") {
    e2e::E2eChannel channel;
    channel.know_chat(401, td_api::make_object<td_api::chatTypeBasicGroup>(1));
    channel.know_chat(404, td_api::make_object<td_api::chatTypePrivate>());
    channel.know_user(410, td_api::make_object<td_api::userTypeBot>());
    channel.know_user(1000, td_api::make_object<td_api::userTypeDeleted>());
    const double accepted = channel.metric("tg_messages_received_total", R"({status="accepted"})");
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");

    channel.inject(e2e::E2eChannel::message(401, 301, "group", 1311));
    channel.inject(e2e::E2eChannel::message(402, 301, "unknown chat", 1312));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 412, "unknown sender", 1313));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 410, "bot", 1314));
    channel.inject(e2e::E2eChannel::message(404, 1000, "deleted", 1315));
    channel.know_chat(402, td_api::make_object<td_api::chatTypePrivate>());
    channel.inject(e2e::E2eChannel::message(402, 301, "known now", 1312));

    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 5);
    CHECK(channel.metric("tg_messages_received_total", R"({status="accepted"})") == accepted + 1);
    CHECK(rows_for(channel, 402, 1312) == 1);
    CHECK(rows_for(channel, 401, 1311) == 0);
    CHECK(rows_for(channel, e2e::kChat, 1313) == 0);
}

TEST_CASE("E2E-CHAT-03 — A sender that is not a user at all", "[e2e][E2E-CHAT-03]") {
    e2e::E2eChannel channel;
    const double accepted = channel.metric("tg_messages_received_total", R"({status="accepted"})");
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");
    auto message = e2e::E2eChannel::message(e2e::kChat, 0, "channel", 1321);
    message->sender_id_ = td_api::make_object<td_api::messageSenderChat>(700);
    channel.inject(std::move(message));

    CHECK(logs_with(channel, spdlog::level::debug, "non-user sender") == 1);
    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 1);
    CHECK(channel.metric("tg_messages_received_total", R"({status="accepted"})") == accepted);
    CHECK(rows_for(channel, e2e::kChat, 1321) == 0);
}

TEST_CASE("E2E-CHAT-04 — Only messageText is answered; a photo is still non-text, and counted by kind",
          "[e2e][E2E-CHAT-04]") {
    e2e::E2eChannel channel;
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");
    const double photo = channel.metric("media_received_total", R"({kind="photo",status="dropped"})");
    const double unknown = channel.metric("media_received_total", R"({kind="unknown",status="dropped"})");
    channel.inject(
        content_message(e2e::kChat, 301, 1331, e2e::kServerTime, td_api::make_object<td_api::messagePhoto>()));
    channel.inject(
        content_message(e2e::kChat, 301, 1332, e2e::kServerTime, td_api::make_object<td_api::messageSticker>()));
    channel.inject(
        content_message(e2e::kChat, 301, 1333, e2e::kServerTime, td_api::make_object<td_api::messageChatAddMembers>()));

    CHECK(logs_with(channel, spdlog::level::trace, "non-text content") == 3);
    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 3);
    CHECK(channel.metric("media_received_total", R"({kind="photo",status="dropped"})") == photo + 1);
    CHECK(channel.metric("media_received_total", R"({kind="unknown",status="dropped"})") == unknown);
}

TEST_CASE("E2E-CHAT-05 — A text message with empty text is dropped with one Warn", "[e2e][E2E-CHAT-05]") {
    e2e::E2eChannel channel;
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 301, "", 1341));

    CHECK(logs_with(channel, spdlog::level::warn, "dropped — empty text chat=403 msg=1341") == 1);
    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 1);
    CHECK(rows_for(channel, e2e::kChat, 1341) == 0);
    CHECK(channel.count_sent(td_api::sendChatAction::ID) == 0);
}

TEST_CASE("E2E-CHAT-06 — The backlog boundary is Telegram's clock: the boundary passes, a second before is dropped",
          "[e2e][E2E-CHAT-06]") {
    e2e::ChannelOptions options;
    options.auto_ready = false;
    e2e::E2eChannel channel{options};
    channel.know_user(301, nullptr, true);
    channel.know_chat(e2e::kChat, td_api::make_object<td_api::chatTypePrivate>());
    const double accepted = channel.metric("tg_messages_received_total", R"({status="accepted"})");
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");

    channel.inject(e2e::E2eChannel::message(e2e::kChat, 301, "before", 1351));
    channel.ready();
    channel.respond_self();
    channel.answer_contacts({301});
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 301, "at boundary", 1352));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 301, "a second before", 1353, e2e::kServerTime - 1));

    CHECK(logs_with(channel, spdlog::level::debug, "backlog before the session was ready") == 1);
    CHECK(channel.metric("tg_messages_received_total", R"({status="accepted"})") == accepted + 1);
    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 2);
    CHECK(rows_for(channel, e2e::kChat, 1352) == 1);
    CHECK(rows_for(channel, e2e::kChat, 1351) == 0);
    CHECK(rows_for(channel, e2e::kChat, 1353) == 0);
}

TEST_CASE("E2E-CHAT-07 — ready without a reported clock is terminal, and fails closed", "[e2e][E2E-CHAT-07]") {
    e2e::ChannelOptions options;
    options.auto_ready = false;
    e2e::E2eChannel channel{options};
    channel.know_user(1000);
    channel.know_chat(e2e::kChat, td_api::make_object<td_api::chatTypePrivate>());
    channel.push_auth_state(td_api::make_object<td_api::authorizationStateReady>());
    REQUIRE(e2e::wait_until([&] { return !channel.errors().empty(); }));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "undatable", 1361));

    CHECK(channel.errors().at(0).code == e2e::core::ErrorCode::channel_connection_fail);
    CHECK(logs_with(channel, spdlog::level::critical, "channel_connection_fail") >= 1);
    CHECK(channel.metric("tg_messages_received_total", R"({status="accepted"})") == 0);
    CHECK(rows_for(channel, e2e::kChat, 1361) == 0);
}

TEST_CASE("E2E-CHAT-08 — A published pair is a duplicate for kSeenTtl, ten minutes on the injected clock",
          "[e2e][E2E-CHAT-08]") {
    e2e::ChannelOptions options;
    options.config.husband_rate.burst = 256;
    options.config.husband_rate.refill_per_sec = 256;
    e2e::E2eChannel channel{options};
    const double accepted = channel.metric("tg_messages_received_total", R"({status="accepted"})");
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");

    channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "again", 1371));
    channel.clock()->advance(std::chrono::minutes{9});
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "again", 1371));
    channel.clock()->advance(std::chrono::minutes{3});
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "again", 1371));

    CHECK(channel.metric("tg_messages_received_total", R"({status="accepted"})") == accepted + 2);
    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 1);
    CHECK(rows_for(channel, e2e::kChat, 1371) == 1);
}

TEST_CASE("E2E-CHAT-09 — The 128-entry cache evicts the oldest entry, never the smallest key", "[e2e][E2E-CHAT-09]") {
    e2e::ChannelOptions options;
    options.config.husband_rate.burst = 256;
    options.config.husband_rate.refill_per_sec = 256;
    e2e::E2eChannel channel{options};
    const double accepted = channel.metric("tg_messages_received_total", R"({status="accepted"})");
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");
    for (std::int64_t id = 1728; id >= 1601; --id)
        channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "burst", id));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "burst", 1600));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "burst", 1601));
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 1000, "burst", 1728));

    CHECK(channel.metric("tg_messages_received_total", R"({status="accepted"})") == accepted + 130);
    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 1);
    std::int64_t drops_1601 = 0;
    std::int64_t drops_1728 = 0;
    for (const auto& line : channel.log().lines()) {
        if (!line.contains("filter drop")) continue;
        if (line.contains("msg=1601")) ++drops_1601;
        if (line.contains("msg=1728")) ++drops_1728;
    }
    CHECK(drops_1601 == 1);
    CHECK(drops_1728 == 0);
    CHECK(rows_for(channel, e2e::kChat, 1728) == 1);
}

TEST_CASE("E2E-CHAT-10 — After stop_accepting() every message is dropped, and commands still run",
          "[e2e][E2E-CHAT-10]") {
    e2e::E2eChannel channel;
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 301, "before", 1549));
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");
    const double sent = channel.metric("tg_messages_sent_total", "{status=\"ok\"}");
    channel.stop_accepting();
    channel.inject(e2e::E2eChannel::message(e2e::kChat, 301, "after", 1550));
    channel.send_command(e2e::kChat, "still answers");
    channel.respond_send(9000, 9001, e2e::kServerTime, "still answers", e2e::kChat);

    CHECK(logs_with(channel, spdlog::level::info, "dropped — shutting down") == 1);
    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 1);
    CHECK(channel.metric("tg_messages_sent_total", "{status=\"ok\"}") == sent + 1);
    CHECK(rows_for(channel, e2e::kChat, 1550) == 0);
}

TEST_CASE("E2E-CHAT-11 — The husband's voice note is published with its attachment, without a download",
          "[e2e][E2E-CHAT-11]") {
    e2e::ChannelOptions options;
    options.media.transcription.endpoint = "http://speech:8000";
    options.media.transcription.model = "small";
    e2e::E2eChannel channel{options};
    const double accepted = channel.metric("tg_messages_received_total", R"({status="accepted"})");
    const double voice = channel.metric("media_received_total", R"({kind="voice",status="accepted"})");
    channel.inject(voice_message(e2e::kChat, 1000, 1801, std::uint64_t{1024} * 1024, 42));

    CHECK(channel.metric("tg_messages_received_total", R"({status="accepted"})") == accepted + 1);
    CHECK(channel.metric("media_received_total", R"({kind="voice",status="accepted"})") == voice + 1);
    CHECK(channel.count_sent(td_api::downloadFile::ID) == 0);
    CHECK(rows_for(channel, e2e::kChat, 1801) == 1);
}

TEST_CASE("E2E-CHAT-12 — With no transcriber configured, the husband's note is a named drop", "[e2e][E2E-CHAT-12]") {
    e2e::E2eChannel channel;
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");
    const double voice = channel.metric("media_received_total", R"({kind="voice",status="dropped"})");
    channel.inject(voice_message(e2e::kChat, 1000, 1802, std::uint64_t{1024} * 1024, 42));

    CHECK(logs_with(channel, spdlog::level::debug, "no transcriber is configured") == 1);
    CHECK(channel.metric("media_received_total", R"({kind="voice",status="dropped"})") == voice + 1);
    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 1);
    CHECK(channel.count_sent(td_api::downloadFile::ID) == 0);
    CHECK(rows_for(channel, e2e::kChat, 1802) == 0);
}

TEST_CASE("E2E-CHAT-13 — A contact's note and an over-cap note are refused before any download", "[e2e][E2E-CHAT-13]") {
    e2e::ChannelOptions options;
    options.media.transcription.endpoint = "http://speech:8000";
    options.media.transcription.model = "small";
    e2e::E2eChannel channel{options};
    const double filtered = channel.metric("tg_messages_received_total", R"({status="filtered"})");
    const double voice = channel.metric("media_received_total", R"({kind="voice",status="dropped"})");
    channel.inject(voice_message(e2e::kChat, 301, 1811, std::uint64_t{1024} * 1024, 30));
    channel.inject(voice_message(e2e::kChat, 1000, 1812, 22020096, 40));
    channel.inject(voice_message(e2e::kChat, 1000, 1813, std::uint64_t{1024} * 1024, 301));

    CHECK(logs_with(channel, spdlog::level::debug, "a contact's voice note is not transcribed") == 1);
    std::int64_t cap_drops = 0;
    for (const auto& line : channel.log().lines())
        if (line.contains("voice note is") && line.contains("over the")) ++cap_drops;
    CHECK(cap_drops == 2);
    CHECK(channel.metric("media_received_total", R"({kind="voice",status="dropped"})") == voice + 3);
    CHECK(channel.metric("tg_messages_received_total", R"({status="filtered"})") == filtered + 3);
    CHECK(channel.count_sent(td_api::downloadFile::ID) == 0);
    CHECK(rows_for(channel, e2e::kChat, 1811) == 0);
}
