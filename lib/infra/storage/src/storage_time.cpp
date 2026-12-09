/** @file storage_time.cpp The text form of a message date: ISO-8601 UTC, whole seconds, fixed width */

#include "storage_time.hpp"

#include <fmt/chrono.h>

#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace aw::smlq_sfw::infra::storage {

namespace {

/* The fixed positions of each numeric field and the one character between them: "YYYY-MM-DDTHH:MM:SSZ". */
struct Field {
    std::size_t at;
    std::size_t length;
};

constexpr std::array<Field, 6> kFields{{{0, 4}, {5, 2}, {8, 2}, {11, 2}, {14, 2}, {17, 2}}};
constexpr std::array<char, 5> kSeparators{{'-', '-', 'T', ':', ':'}};
constexpr std::array<std::size_t, 5> kSeparatorAt{{4, 7, 10, 13, 16}};
constexpr std::size_t kTextLength = 20;

bool parse_field(std::string_view text, Field field, int& value) {
    const auto* const begin = text.data() + field.at;
    const auto* const end = begin + field.length;
    const auto result = std::from_chars(begin, end, value);
    return result.ec == std::errc{} && result.ptr == end;
}

} // namespace

std::string format_timestamp(core::Timestamp value) {
    return fmt::format("{:%Y-%m-%dT%H:%M:%SZ}", std::chrono::floor<std::chrono::seconds>(value));
}

std::optional<core::Timestamp> parse_timestamp(std::string_view text) {
    if (text.size() != kTextLength || text.back() != 'Z') return std::nullopt;
    for (std::size_t i = 0; i < kSeparators.size(); ++i) {
        if (text.at(kSeparatorAt.at(i)) != kSeparators.at(i)) return std::nullopt;
    }
    std::array<int, 6> parts{};
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (!parse_field(text, kFields.at(i), parts.at(i))) return std::nullopt;
    }
    const std::chrono::year_month_day calendar{std::chrono::year{parts.at(0)},
                                               std::chrono::month{static_cast<unsigned>(parts.at(1))},
                                               std::chrono::day{static_cast<unsigned>(parts.at(2))}};
    if (!calendar.ok()) return std::nullopt;
    return core::Timestamp{std::chrono::sys_days{calendar} + std::chrono::hours{parts.at(3)} +
                           std::chrono::minutes{parts.at(4)} + std::chrono::seconds{parts.at(5)}};
}

} // namespace aw::smlq_sfw::infra::storage
