/** @file test_inbound_media.cpp The voice branch of the filter: what a voice note must be to be published, and what
    every refusal is counted as — every case tagged with its RULE-* ID */

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"
#include "core/trace_id.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>
#include <fmt/core.h>
#include <spdlog/common.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace td_api = td::td_api;
namespace core = aw::smlq_sfw::core;
using aw::smlq_sfw::core::ReceiveStatus;

namespace {

/* The fixture's names, as declarations: the lint forbids a using-directive and the header's namespace keeps them
   out of every other includer. */
using channel_tg_test::Fixture;
using channel_tg_test::kChat;
using channel_tg_test::kFriend;
using channel_tg_test::kHusband;
using channel_tg_test::LogCapture;

/* The hearing phase's channel half (RULE-CHAT-13): a voice note from the husband, when a transcriber is configured and
   the note is inside both caps, is published with its Telegram handle — and nothing is downloaded by the filter. */
TEST_CASE("channel_tg: a voice note from the husband is published with its attachment, without a download",
          "[channel_tg][filter][RULE-CHAT-13]") {
    constexpr std::uint64_t kCap = std::uint64_t{20} * 1024U * 1024U;
    Fixture f{channel_tg_test::hearing_config()};
    f.authorize();

    f.feed_voice(kHusband, 1024, 5);

    const auto events = f.published();
    REQUIRE(events.size() == 1);
    CHECK(events.at(0).message.text.empty());
    REQUIRE(events.at(0).message.attachment.has_value());
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — REQUIRE above asserts the value is there
    const auto& attachment = *events.at(0).message.attachment;
    CHECK(attachment.kind == core::channel::MediaKind::voice);
    CHECK(attachment.file_id != 0);
    CHECK(attachment.size_bytes == 1024);
    CHECK(attachment.duration_seconds == 5);
    CHECK_FALSE(attachment.unique_id.empty());
    /* The two edge values: exactly at a cap passes, as `<=` says. */
    f.feed_voice(kHusband, kCap, 300);
    CHECK(f.published().size() == 2);

    /* Nothing asked TDLib for a byte: the filter decides on the message's own numbers. */
    CHECK(f.count_sent(td_api::getFile::ID) == 0);
    CHECK(f.count_sent(td_api::downloadFile::ID) == 0);
    CHECK(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::accepted, ReceiveStatus::accepted});
    CHECK(f.telemetry->media() == std::vector<std::pair<core::channel::MediaKind, core::MediaStatus>>{
                                      {core::channel::MediaKind::voice, core::MediaStatus::accepted},
                                      {core::channel::MediaKind::voice, core::MediaStatus::accepted}});
}

TEST_CASE("channel_tg: a contact's voice note is dropped, not transcribed", "[channel_tg][filter][RULE-CHAT-13][log]") {
    LogCapture logs;
    Fixture f{channel_tg_test::hearing_config()};
    f.load_contacts({kFriend});

    f.feed_voice(kFriend, 1024, 5);

    CHECK(f.published().empty());
    CHECK(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered});
    CHECK(f.telemetry->media() == std::vector<std::pair<core::channel::MediaKind, core::MediaStatus>>{
                                      {core::channel::MediaKind::voice, core::MediaStatus::dropped}});
    /* One named reason, at Debug: a contact's spoken message is not the owner's to have transcribed. */
    const auto line =
        logs.line_containing(spdlog::level::level_enum::debug, "a contact's voice note is not transcribed");
    REQUIRE(line.contains(fmt::format("sender={}", kFriend)));
}

TEST_CASE("channel_tg: without a configured transcriber a voice note is a named drop",
          "[channel_tg][filter][RULE-CHAT-13][log]") {
    LogCapture logs;
    Fixture f; /* the media section's default: an empty endpoint is the feature off */
    f.authorize();

    f.feed_voice(kHusband, 1024, 5);

    CHECK(f.published().empty());
    CHECK(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered});
    CHECK(f.telemetry->media() == std::vector<std::pair<core::channel::MediaKind, core::MediaStatus>>{
                                      {core::channel::MediaKind::voice, core::MediaStatus::dropped}});
    CHECK_FALSE(logs.line_containing(spdlog::level::level_enum::debug, "no transcriber is configured").empty());
    CHECK(f.count_sent(td_api::downloadFile::ID) == 0);
}

TEST_CASE("channel_tg: an oversized or overlong voice note is refused before a download",
          "[channel_tg][filter][RULE-CHAT-13][log]") {
    LogCapture logs;
    constexpr std::uint64_t kCap = std::uint64_t{20} * 1024U * 1024U;
    Fixture f{channel_tg_test::hearing_config()};
    f.authorize();

    f.feed_voice(kHusband, kCap + 1, 5);
    f.feed_voice(kHusband, 1024, 301);

    CHECK(f.published().empty());
    CHECK(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered, ReceiveStatus::filtered});
    const auto large = logs.line_containing(spdlog::level::level_enum::debug, "over the 20971520-byte cap");
    REQUIRE(large.contains(fmt::format("{} bytes", kCap + 1)));
    CHECK_FALSE(logs.line_containing(spdlog::level::level_enum::debug, "over the 300s cap").empty());
    /* The caps are Telegram's own numbers on the message, so the check is before any byte is asked for. */
    CHECK(f.count_sent(td_api::getFile::ID) == 0);
    CHECK(f.count_sent(td_api::downloadFile::ID) == 0);
}

/* RULE-CHAT-06 keeps its wording for everything but the husband's voice note: a photo is still dropped as non-text, and
   the family counts it by the kind it carried. */
TEST_CASE("channel_tg: a photo is still non-text, and counted by kind", "[channel_tg][filter][RULE-CHAT-06]") {
    Fixture f;
    f.authorize();

    auto m = f.make_msg(kChat, kHusband, "x");
    m->content_ = td_api::make_object<td_api::messagePhoto>();
    f.feed(std::move(m));

    CHECK(f.published().empty());
    CHECK(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered});
    CHECK(f.telemetry->media() == std::vector<std::pair<core::channel::MediaKind, core::MediaStatus>>{
                                      {core::channel::MediaKind::photo, core::MediaStatus::dropped}});
}

} // namespace
