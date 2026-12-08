/** @file tdlib.hpp TDLib object builders and the outbound inspectors — test support, never public */

/* Hand-written guard: llvm-header-guard only derives guards from include/ paths, which a test header does not have. */
#ifndef CHANNEL_TG_TESTS_FIXTURES_TDLIB_HPP
#define CHANNEL_TG_TESTS_FIXTURES_TDLIB_HPP

#include <td/telegram/td_api.h>
#include <td/telegram/td_api.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <ranges>
#include <string>
#include <string_view>

namespace channel_tg_test {

namespace td_api = td::td_api;

/* A regular user: what a test user is unless the test says otherwise. */
inline td_api::object_ptr<td_api::user> make_user(std::int64_t id) {
    auto u = td_api::make_object<td_api::user>();
    u->id_ = id;
    u->type_ = td_api::make_object<td_api::userTypeRegular>();
    return u;
}

/* What the channel built for a sent sendMessage: its text, and the message it replies to. */
inline std::string text_of(const td_api::sendMessage& s) {
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI; other content fails
    return static_cast<const td_api::inputMessageText&>(*s.input_message_content_).text_->text_;
}

inline std::optional<std::int64_t> reply_of(const td_api::sendMessage& s) {
    if (!s.reply_to_ || s.reply_to_->get_id() != td_api::inputMessageReplyToMessage::ID) return std::nullopt;
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-static-cast-downcast) — TDLib has no RTTI
    return static_cast<const td_api::inputMessageReplyToMessage&>(*s.reply_to_).message_id_;
}

/* Code points of a UTF-8 text, to assert that every part stays within Telegram's limit. */
inline std::size_t code_points(std::string_view text) {
    return static_cast<std::size_t>(
        std::ranges::count_if(text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; }));
}

/* U+00E9 (LATIN SMALL LETTER E WITH ACUTE): two bytes, one UTF-16 unit. */
constexpr std::string_view kTwoByte = "\xC3\xA9";
/* U+1F600: four bytes, two UTF-16 units — the character that makes the two counts differ. */
constexpr std::string_view kAstral = "\xF0\x9F\x98\x80";

} // namespace channel_tg_test

#endif // CHANNEL_TG_TESTS_FIXTURES_TDLIB_HPP
