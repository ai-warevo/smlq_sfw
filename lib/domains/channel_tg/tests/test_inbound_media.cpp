/** @file test_inbound_media.cpp The two media branches of the filter — a voice note (RULE-CHAT-13) and an image
    (RULE-CHAT-14): what each must be to be published, what every refusal is counted as, and what a kind no phase
    reads still is — every case tagged with its RULE-* ID */

#include "channel_fixture.hpp"

#include "core/events/channel.hpp"
#include "core/trace_id.hpp"

#include <aw/tpl/threading/tasks/task.hpp>
#include <catch2/catch_test_macros.hpp>
#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>
#include <fmt/core.h>
#include <spdlog/common.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <ranges>
#include <string>
#include <string_view>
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
using channel_tg_test::kStickerThumbnailBytes;
using channel_tg_test::LogCapture;
using channel_tg_test::MediaKind;
using core::MediaStatus;

/* The three kinds RULE-CHAT-14 admits, in the order the cases feed them. */
constexpr std::array kImageKinds{MediaKind::photo, MediaKind::sticker, MediaKind::video_note};

/* Every captured line logged at `level` or above: what an operator sees at that level. */
std::vector<std::string> lines_at_least(const LogCapture& logs, spdlog::level::level_enum level) {
    std::vector<std::string> out;
    for (const auto& line : logs.lines()) {
        const auto close = line.find(']');
        if (close == std::string::npos) continue;
        if (spdlog::level::from_str(line.substr(1, close - 1)) >= level) out.push_back(line);
    }
    return out;
}

/* How many lines logged exactly at `level` contain `text`. */
std::size_t count_lines(const LogCapture& logs, spdlog::level::level_enum level, std::string_view text) {
    const auto prefix = fmt::format("[{}] ", spdlog::level::to_string_view(level));
    return static_cast<std::size_t>(std::ranges::count_if(
        logs.lines(), [&](const std::string& line) { return line.starts_with(prefix) && line.contains(text); }));
}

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

/* RULE-CHAT-06 keeps its wording for everything the two media branches do not admit: a kind core names but no phase
   reads is dropped as non-text and counted by what it is, and a photo TDLib sent no file for — nothing a download
   could ask for — is dropped the same way, without being counted as media. */
TEST_CASE("channel_tg: a kind no phase reads is still non-text, and counted by kind",
          "[channel_tg][filter][RULE-CHAT-06][log]") {
    LogCapture logs;
    Fixture f;
    f.authorize();

    f.feed(f.make_content_msg(kChat, kHusband, td_api::make_object<td_api::messageVideo>()));
    f.feed(f.make_content_msg(kChat, kHusband, td_api::make_object<td_api::messagePhoto>()));
    f.feed(f.make_content_msg(kChat, kHusband, td_api::make_object<td_api::messageChatAddMembers>()));

    CHECK(f.published().empty());
    CHECK(f.telemetry->received() ==
          std::vector<ReceiveStatus>{ReceiveStatus::filtered, ReceiveStatus::filtered, ReceiveStatus::filtered});
    CHECK(count_lines(logs, spdlog::level::level_enum::trace, "filter drop — non-text content") == 3);
    CHECK(f.telemetry->media() ==
          std::vector<std::pair<MediaKind, MediaStatus>>{{MediaKind::video, MediaStatus::dropped}});
}

/* The seeing phase's channel half (RULE-CHAT-14): a photo, a sticker and a video-note thumbnail from the husband, with
   vision on and inside the image cap, are published with Telegram's handle of the still and no text — and nothing is
   downloaded by the filter. The default media section is the one an operator gets. */
TEST_CASE("channel_tg: the husband's photo, sticker and video-note thumbnail are published with their attachments",
          "[channel_tg][filter][RULE-CHAT-14][log]") {
    LogCapture logs;
    constexpr std::uint64_t kCap = std::uint64_t{20} * 1024U * 1024U;
    Fixture f;
    f.authorize();

    /* Exactly at a cap passes, as `<=` says. */
    for (const auto kind : kImageKinds)
        f.feed_image(kind, kHusband, kCap);

    const auto events = f.published();
    REQUIRE(events.size() == kImageKinds.size());
    for (std::size_t index = 0; index < events.size(); ++index) {
        const auto& message = events.at(index).message;
        CHECK(message.text.empty());
        REQUIRE(message.attachment.has_value());
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — REQUIRE above asserts the value is there
        const auto& attachment = *message.attachment;
        CHECK(attachment.kind == kImageKinds.at(index));
        CHECK(attachment.file_id != 0);
        CHECK(attachment.size_bytes == kCap);
        CHECK(attachment.duration_seconds == 0);
        CHECK_FALSE(attachment.unique_id.empty());
        /* Neither Telegram's handle nor its stable id reaches a log line at any level. */
        for (const auto& line : logs.lines()) {
            CHECK_FALSE(line.contains(attachment.unique_id));
            CHECK_FALSE(line.contains(fmt::format("file_id={}", attachment.file_id)));
        }
    }
    /* The size is named at Debug, where the cap refusal reports it, and never at Info or above. */
    for (const auto& line : lines_at_least(logs, spdlog::level::level_enum::info))
        CHECK_FALSE(line.contains("bytes"));

    /* Nothing asked TDLib for a byte: the filter decides on the message's own numbers. */
    CHECK(f.count_sent(td_api::getFile::ID) == 0);
    CHECK(f.count_sent(td_api::downloadFile::ID) == 0);
    CHECK(f.telemetry->received() == std::vector<ReceiveStatus>(kImageKinds.size(), ReceiveStatus::accepted));
    CHECK(f.telemetry->media() ==
          std::vector<std::pair<MediaKind, MediaStatus>>{{MediaKind::photo, MediaStatus::accepted},
                                                         {MediaKind::sticker, MediaStatus::accepted},
                                                         {MediaKind::video_note, MediaStatus::accepted}});
}

/* What the describer will get is a still. A video note is its thumbnail, never its video file; a sticker that is not a
   still — animated, a Lottie file no vision model reads — is the thumbnail Telegram made of it; and a photo is its
   largest size, wherever in the list that one sits. */
TEST_CASE("channel_tg: a moving image travels by its thumbnail and a photo by its largest size",
          "[channel_tg][filter][RULE-CHAT-14]") {
    Fixture f;
    f.authorize();

    f.feed_image(MediaKind::video_note, kHusband, 1024);
    f.feed(f.make_image_msg(MediaKind::sticker, kChat, kHusband, 1024, /*still=*/false));
    f.feed(f.make_photo_msg(kChat, kHusband, 8192, /*largest_first=*/true));

    const auto events = f.published();
    REQUIRE(events.size() == 3);
    for (const auto& event : events) {
        REQUIRE(event.message.attachment.has_value());
        // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — the REQUIRE above asserts the value is there
        CHECK(event.message.attachment->duration_seconds == 0);
    }
    // NOLINTBEGIN(bugprone-unchecked-optional-access) — the loop's REQUIRE asserts every value is there
    CHECK(events.at(0).message.attachment->size_bytes == 1024); /* the thumbnail, not the 1025-byte video */
    CHECK(events.at(1).message.attachment->size_bytes == kStickerThumbnailBytes); /* not the animation */
    CHECK(events.at(2).message.attachment->size_bytes == 8192); /* the large size, though it came first */
    // NOLINTEND(bugprone-unchecked-optional-access)
}

TEST_CASE("channel_tg: a contact's image is dropped, not described, unless the operator opted in",
          "[channel_tg][filter][RULE-CHAT-14][log]") {
    LogCapture logs;
    {
        Fixture f; /* the default section: a contact's images are not analysed */
        f.load_contacts({kFriend});

        f.feed_image(MediaKind::photo, kFriend, 1024);
        f.feed_image(MediaKind::photo, kHusband, 1024);

        /* One named reason, at Debug: a contact's picture is not the owner's to have described — and the husband's own,
           sent right after it, is answered, so the rule is about whose image it is. */
        const auto events = f.published();
        REQUIRE(events.size() == 1);
        CHECK(events.front().message.sender_user_id == kHusband);
        const auto line = logs.line_containing(spdlog::level::level_enum::debug, "a contact's image is not described");
        REQUIRE(line.contains(fmt::format("sender={}", kFriend)));
        CHECK(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered, ReceiveStatus::accepted});
        CHECK(f.telemetry->media() ==
              std::vector<std::pair<MediaKind, MediaStatus>>{{MediaKind::photo, MediaStatus::dropped},
                                                             {MediaKind::photo, MediaStatus::accepted}});
    }
    {
        core::MediaConfig media;
        media.analyse_contacts = true;
        Fixture f{media};
        f.load_contacts({kFriend});

        f.feed_image(MediaKind::sticker, kFriend, 1024);

        REQUIRE(f.published().size() == 1);
        CHECK(f.telemetry->media() ==
              std::vector<std::pair<MediaKind, MediaStatus>>{{MediaKind::sticker, MediaStatus::accepted}});
    }
}

TEST_CASE("channel_tg: with vision off, the husband's image is a named drop",
          "[channel_tg][filter][RULE-CHAT-14][log]") {
    LogCapture logs;
    core::MediaConfig media;
    media.vision_enabled = false;
    Fixture f{media};
    f.authorize();

    f.feed_image(MediaKind::video_note, kHusband, 1024);

    CHECK(f.published().empty());
    CHECK(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered});
    CHECK(f.telemetry->media() ==
          std::vector<std::pair<MediaKind, MediaStatus>>{{MediaKind::video_note, MediaStatus::dropped}});
    CHECK_FALSE(logs.line_containing(spdlog::level::level_enum::debug, "vision is off, no image is described").empty());
    CHECK(f.count_sent(td_api::downloadFile::ID) == 0);
}

TEST_CASE("channel_tg: an image over media.max_image_bytes is refused before a download",
          "[channel_tg][filter][RULE-CHAT-14][log]") {
    LogCapture logs;
    core::MediaConfig media;
    media.max_image_bytes = 4096;
    Fixture f{media};
    f.authorize();

    f.feed_image(MediaKind::sticker, kHusband, 4097);
    f.feed_image(MediaKind::sticker, kHusband, 4096);

    /* One byte over is dropped by name; exactly at the cap passes. */
    REQUIRE(f.published().size() == 1);
    CHECK_FALSE(
        logs.line_containing(spdlog::level::level_enum::debug, "image is 4097 bytes, over the 4096-byte cap").empty());
    CHECK(f.telemetry->received() == std::vector<ReceiveStatus>{ReceiveStatus::filtered, ReceiveStatus::accepted});
    CHECK(f.telemetry->media() ==
          std::vector<std::pair<MediaKind, MediaStatus>>{{MediaKind::sticker, MediaStatus::dropped},
                                                         {MediaKind::sticker, MediaStatus::accepted}});
    /* The cap is Telegram's own number on the message, so the check is before any byte is asked for. */
    CHECK(f.count_sent(td_api::getFile::ID) == 0);
    CHECK(f.count_sent(td_api::downloadFile::ID) == 0);
}

} // namespace
