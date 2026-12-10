/** @file reply_style.cpp ReplyStyle::render: decode the reply into code points, mark what a typo must leave alone, make
    at most one swap and one substitution, and rebuild from the bytes that were not edited */

#include "character/reply_style.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace aw::smlq_sfw::brain {

namespace {

/* 2 % of the 1,000-value draw, twice: once for the adjacent swap, once for the neighbour substitution. */
constexpr std::uint32_t kTypoRate = 20;

/* One code point of the reply, with the bytes it occupies in the source and, once a substitution has replaced it, the
   bytes that stand in. `editable` is false for anything the typo passes must not move or change. */
struct Glyph {
    std::size_t begin = 0;
    std::size_t length = 0;
    char32_t value = 0;
    bool editable = false;
    std::string replacement;
};

bool is_latin_letter(char32_t value) {
    return (value >= 'a' && value <= 'z') || (value >= 'A' && value <= 'Z');
}

/* А..я and Ё/ё: the Russian alphabet is one contiguous range above the Latin one, with the two ё forms outside it. */
bool is_cyrillic_letter(char32_t value) {
    return (value >= 0x0410 && value <= 0x044F) || value == 0x0401 || value == 0x0451;
}

bool is_letter(char32_t value) {
    return is_latin_letter(value) || is_cyrillic_letter(value);
}

char32_t to_lower(char32_t value) {
    if (value >= 'A' && value <= 'Z') return value + 0x20;
    if (value >= 0x0410 && value <= 0x042F) return value + 0x20;
    if (value == 0x0401) return 0x0451;
    return value;
}

char32_t to_upper(char32_t value) {
    if (value >= 'a' && value <= 'z') return value - 0x20;
    if (value >= 0x0430 && value <= 0x044F) return value - 0x20;
    if (value == 0x0451) return 0x0401;
    return value;
}

bool is_lower_letter(char32_t value) {
    return is_letter(value) && to_lower(value) == value;
}

/* The two layouts' rows in keyboard order, lowercase: a neighbour is the key beside it on the same row. `ё` is the key
   left of the top row, as it is on the Russian keyboard; the English rows are qwerty. */
constexpr std::array<std::u32string_view, 3> kRuRows = {U"ёйцукенгшщзхъ", U"фывапролджэ", U"ячсмтьбю"};
constexpr std::array<std::u32string_view, 3> kEnRows = {U"qwertyuiop", U"asdfghjkl", U"zxcvbnm"};

/* The key beside `lower` on `row`, preferring the left one when `left` is set and the right one otherwise; the other
   side when the preferred one is the row's edge, and 0 when the letter is not in the row. */
char32_t neighbour_in(std::u32string_view row, char32_t lower, bool left) {
    const auto at = row.find(lower);
    if (at == std::u32string_view::npos) return 0;
    const bool preferred_exists = left ? at > 0 : at + 1 < row.size();
    if (preferred_exists) return row.at(left ? at - 1 : at + 1);
    return row.at(left ? at + 1 : at - 1);
}

/* The letter one key beside `value` in its layout, or 0 when it is in neither layout. */
char32_t keyboard_neighbour(char32_t value, bool left) {
    const auto lower = to_lower(value);
    for (const auto row : kRuRows) {
        if (const auto found = neighbour_in(row, lower, left); found != 0) return found;
    }
    for (const auto row : kEnRows) {
        if (const auto found = neighbour_in(row, lower, left); found != 0) return found;
    }
    return 0;
}

std::string utf8_encode(char32_t value) {
    std::string out;
    if (value < 0x80) {
        out.push_back(static_cast<char>(value));
    } else if (value < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (value >> 6)));
        out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
    } else if (value < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (value >> 12)));
        out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (value >> 18)));
        out.push_back(static_cast<char>(0x80 | ((value >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((value >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (value & 0x3F)));
    }
    return out;
}

/* The reply as code points. A byte that starts no complete UTF-8 sequence is a glyph of its own: malformed text passes
   through unchanged instead of being "repaired" by a typo. */
std::vector<Glyph> decode(std::string_view text) {
    std::vector<Glyph> glyphs;
    glyphs.reserve(text.size());
    for (std::size_t at = 0; at < text.size();) {
        const auto lead = static_cast<unsigned char>(text.at(at));
        std::size_t length = 1;
        char32_t value = lead;
        if ((lead & 0xE0) == 0xC0) {
            length = 2;
            value = static_cast<char32_t>(lead & 0x1F);
        } else if ((lead & 0xF0) == 0xE0) {
            length = 3;
            value = static_cast<char32_t>(lead & 0x0F);
        } else if ((lead & 0xF8) == 0xF0) {
            length = 4;
            value = static_cast<char32_t>(lead & 0x07);
        }
        bool complete = length > 1 && length <= text.size() - at;
        for (std::size_t index = 1; complete && index < length; ++index) {
            const auto next = static_cast<unsigned char>(text.at(at + index));
            if ((next & 0xC0) != 0x80) {
                complete = false;
                break;
            }
            value = static_cast<char32_t>((value << 6) | static_cast<char32_t>(next & 0x3F));
        }
        if (!complete) {
            length = 1;
            value = lead;
        }
        glyphs.push_back(Glyph{.begin = at, .length = length, .value = value, .editable = false, .replacement = {}});
        at += length;
    }
    return glyphs;
}

bool is_space(char byte) {
    return byte == ' ' || byte == '\t' || byte == '\n' || byte == '\r';
}

bool is_ascii_letter(char byte) {
    return (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z');
}

bool is_ascii_digit(char byte) {
    return byte >= '0' && byte <= '9';
}

bool is_ascii_alnum(char byte) {
    return is_ascii_letter(byte) || is_ascii_digit(byte);
}

/* A word's own punctuation is not part of it: `привет.` is the word, a sentence's full stop is not. */
std::string_view trim_punctuation(std::string_view word) {
    constexpr std::string_view kLeading = "(\"'«„[";
    constexpr std::string_view kTrailing = ".,;:!?)\"'»“”…]";
    while (!word.empty() && kLeading.contains(word.front()))
        word.remove_prefix(1);
    while (!word.empty() && kTrailing.contains(word.back()))
        word.remove_suffix(1);
    return word;
}

/* Whether one whitespace-delimited word is a token a typo must leave alone: a URL, a path, an identifier-like run, or
   a host or file name. A word is judged as a whole, so no letter of a URL is ever touched. */
bool is_structural(std::string_view word) {
    const auto token = trim_punctuation(word);
    if (token.empty()) return true;
    /* A URL: its scheme, or a www host. A bare host's dotted tail is the next check's. */
    if (token.contains("://") || token.starts_with("www.")) return true;
    /* A path: a leading separator or home shorthand, a drive letter, or a backslash anywhere. */
    if (const char first = token.front(); first == '/' || first == '\\' || first == '~') return true;
    if (token.starts_with("./") || token.starts_with("../")) return true;
    if (token.size() >= 3 && is_ascii_letter(token.at(0)) && token.at(1) == ':' &&
        (token.at(2) == '\\' || token.at(2) == '/')) {
        return true;
    }
    if (token.contains('\\')) return true;
    /* The rest is an ASCII shape: a Russian word is a word whatever it looks like. */
    if (!std::ranges::all_of(token, [](char byte) { return static_cast<unsigned char>(byte) < 0x80; })) return false;
    /* An identifier-like run: a snake_case name, a camelCase hump, or a digit beside a letter (`x86_64`, `0x1f`). */
    if (token.contains('_')) return true;
    for (std::size_t at = 1; at < token.size(); ++at) {
        const char previous = token.at(at - 1);
        const char current = token.at(at);
        if (is_ascii_alnum(previous) && is_ascii_alnum(current) &&
            (is_ascii_digit(previous) != is_ascii_digit(current)))
            return true;
        if (previous >= 'a' && previous <= 'z' && current >= 'A' && current <= 'Z') return true;
    }
    /* A host or a file name: a dotted ASCII tail of two to ten characters, `t.me` and `state.sqlite3` alike. A
       sentence's full stop was trimmed, and `т.е` is not ASCII. */
    const auto dot = token.rfind('.');
    if (dot == std::string_view::npos || dot == 0) return false;
    const auto tail = token.substr(dot + 1);
    return tail.size() >= 2 && tail.size() <= 10 && std::ranges::all_of(tail, is_ascii_alnum);
}

/* Only letters are edited at all, and a word that is a URL, a path or an identifier is marked whole: an emoji
   sequence, punctuation and a combining mark are never part of an edit, because none of them is a letter. */
void mark_editable(std::vector<Glyph>& glyphs, std::string_view text) {
    for (auto& glyph : glyphs)
        glyph.editable = is_letter(glyph.value);
    std::size_t glyph_index = 0;
    for (std::size_t at = 0; at < text.size();) {
        while (at < text.size() && is_space(text.at(at)))
            ++at;
        const auto start = at;
        while (at < text.size() && !is_space(text.at(at)))
            ++at;
        if (start == at) break;
        if (!is_structural(text.substr(start, at - start))) continue;
        while (glyph_index < glyphs.size() && glyphs.at(glyph_index).begin < at) {
            if (glyphs.at(glyph_index).begin >= start) glyphs.at(glyph_index).editable = false;
            ++glyph_index;
        }
    }
}

/* The first glyph of every adjacent pair a swap may exchange: both lowercase letters outside a structural word. A
   capital never moves, so no word starts with a lowercase letter. */
std::vector<std::size_t> swap_slots(const std::vector<Glyph>& glyphs) {
    std::vector<std::size_t> slots;
    for (std::size_t at = 0; at + 1 < glyphs.size(); ++at) {
        if (glyphs.at(at).editable && glyphs.at(at + 1).editable && is_lower_letter(glyphs.at(at).value) &&
            is_lower_letter(glyphs.at(at + 1).value)) {
            slots.push_back(at);
        }
    }
    return slots;
}

/* Every glyph a substitution may change: a letter outside a structural word that has a neighbour in its layout. */
std::vector<std::size_t> substitution_slots(const std::vector<Glyph>& glyphs) {
    std::vector<std::size_t> slots;
    for (std::size_t at = 0; at < glyphs.size(); ++at) {
        if (glyphs.at(at).editable && keyboard_neighbour(glyphs.at(at).value, true) != 0) slots.push_back(at);
    }
    return slots;
}

void apply_swap(std::vector<Glyph>& glyphs, const typo_draw_fn& draw) {
    const auto slots = swap_slots(glyphs);
    if (slots.empty()) return;
    const auto slot = slots.at(draw() % slots.size());
    std::swap(glyphs.at(slot), glyphs.at(slot + 1));
}

/* The neighbour keeps the source letter's case: a substituted capital stays a capital. */
void apply_substitution(std::vector<Glyph>& glyphs, const typo_draw_fn& draw) {
    const auto slots = substitution_slots(glyphs);
    if (slots.empty()) return;
    auto& glyph = glyphs.at(slots.at(draw() % slots.size()));
    const auto lower = keyboard_neighbour(glyph.value, draw() % 2 == 0);
    if (lower == 0) return;
    const auto replacement = glyph.value == to_upper(glyph.value) ? to_upper(lower) : lower;
    glyph.value = replacement;
    glyph.replacement = utf8_encode(replacement);
}

/* The source bytes of every glyph that was not substituted, in the order the passes left: a swapped pair is two
   glyphs exchanging places and nothing more. */
std::string rebuild(const std::vector<Glyph>& glyphs, std::string_view source) {
    std::string out;
    out.reserve(source.size());
    for (const auto& glyph : glyphs) {
        if (!glyph.replacement.empty()) {
            out += glyph.replacement;
        } else {
            out.append(source.substr(glyph.begin, glyph.length));
        }
    }
    return out;
}

} // namespace

std::string ReplyStyle::render(std::string_view reply) const {
    /* Off, empty, or no source of randomness: the reply is the model's, byte for byte, and nothing is drawn. */
    if (!enabled_ || !draw_ || reply.empty()) return std::string{reply};
    auto glyphs = decode(reply);
    mark_editable(glyphs, reply);
    if (draw_() < kTypoRate) apply_swap(glyphs, draw_);
    if (draw_() < kTypoRate) apply_substitution(glyphs, draw_);
    return rebuild(glyphs, reply);
}

} // namespace aw::smlq_sfw::brain
