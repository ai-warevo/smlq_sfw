/** @file reply_chunks.cpp The reply cut at sentence and paragraph boundaries, never mid-word, under a 1,000-character
    ceiling */

#include "turn/reply_chunks.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace aw::smlq_sfw::brain {

namespace {

/* U+2026, the one terminator that is not ASCII, by its three bytes: no compiler's code page can change them. */
constexpr std::string_view kEllipsis = "\xE2\x80\xA6";

/* Two line breaks in one run of blanks make a blank line, which is a paragraph break. */
constexpr std::size_t kParagraphBreaks = 2;

enum class Kind : std::uint8_t { blank, terminator, other };

/* A continuation byte belongs to the character before it, so a character is a byte that is not one: the way the
   reply's own caps and the channel's splitter count them. */
bool is_continuation(char byte) {
    return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
}

/* The characters in `text`. */
std::size_t code_points(std::string_view text) {
    return static_cast<std::size_t>(std::ranges::count_if(text, [](char byte) { return !is_continuation(byte); }));
}

/* The byte after the character that starts at `at`. */
std::size_t glyph_end(std::string_view text, std::size_t at) {
    std::size_t end = at + 1;
    while (end < text.size() && is_continuation(text.at(end)))
        ++end;
    return end;
}

Kind kind_at(std::string_view text, std::size_t at) {
    const auto lead = static_cast<unsigned char>(text.at(at));
    const bool blank = lead == ' ' || lead == '\t' || lead == '\n' || lead == '\r' || lead == '\f' || lead == '\v';
    if (blank) return Kind::blank;
    if (lead == '.' || lead == '!' || lead == '?') return Kind::terminator;
    return text.substr(at).starts_with(kEllipsis) ? Kind::terminator : Kind::other;
}

/* A piece of the reply between two natural cuts, [begin, end): it begins and ends on a non-blank character. */
struct Span {
    std::size_t begin;
    std::size_t end;
};

/* The reply's pieces between its sentence ends and paragraph breaks, before the ceiling is applied. */
std::vector<Span> spans(std::string_view reply) {
    std::vector<Span> out;
    std::size_t begin = 0;
    std::size_t end = 0;
    bool open = false;
    bool closed = false;    /* the piece's last character is a terminator */
    std::size_t blanks = 0; /* the blanks since that character */
    std::size_t breaks = 0; /* and the line breaks among them */
    for (std::size_t at = 0; at < reply.size(); at = glyph_end(reply, at)) {
        const Kind kind = kind_at(reply, at);
        if (kind == Kind::blank) {
            ++blanks;
            if (reply.at(at) == '\n') ++breaks;
            continue;
        }
        /* The blanks before this character end the piece when a sentence ended before them — a terminator another
         * character closes at once is no end — or when they hold a blank line. */
        const bool sentence_end = closed && blanks > 0;
        if (open && (sentence_end || breaks >= kParagraphBreaks)) {
            out.push_back(Span{begin, end});
            open = false;
        }
        blanks = 0;
        breaks = 0;
        if (!open) begin = at;
        open = true;
        end = glyph_end(reply, at);
        closed = kind == Kind::terminator;
    }
    if (open) out.push_back(Span{begin, end});
    return out;
}

/* The byte after the `count`-th character from `at`, on a character's edge. */
std::size_t chars_end(std::string_view text, std::size_t at, std::size_t count) {
    for (std::size_t index = 0; index < count; ++index)
        at = glyph_end(text, at);
    return at;
}

/* The byte after the word that starts at `at`: the first blank or `limit`, whichever comes first. */
std::size_t word_end(std::string_view text, std::size_t at, std::size_t limit) {
    while (at < limit && kind_at(text, at) != Kind::blank)
        at = glyph_end(text, at);
    return at;
}

/* The piece as chunks under the ceiling: one when it fits, else as many whole words as fit — the last blank before
   the ceiling is the cut — and the ceiling itself for a run without a blank. */
void append_under_ceiling(std::string_view reply, std::size_t begin, std::size_t end, std::vector<std::string>& out) {
    for (std::size_t start = begin; start < end;) {
        std::size_t cut = start; /* after the last whole word that fits; still `start` when none does */
        std::size_t chars = 0;   /* the characters from `start` up to the next word, blanks included */
        for (std::size_t at = start; at < end;) {
            const std::size_t word = word_end(reply, at, end);
            if (word == at) { /* a blank */
                ++chars;
                at = glyph_end(reply, at);
                continue;
            }
            const std::size_t width = code_points(reply.substr(at, word - at));
            if (chars + width > kReplyChunkMaxChars) break;
            chars += width;
            cut = word;
            at = word;
        }
        /* A run with no blank has no word to cut at: its first word is over the ceiling, so the ceiling is the cut
         * inside it — the last resort. */
        if (cut == start) cut = chars_end(reply, start, kReplyChunkMaxChars);
        out.emplace_back(reply.substr(start, cut - start));
        /* The blanks at the cut belong to neither chunk. */
        start = cut;
        while (start < end && kind_at(reply, start) == Kind::blank)
            start = glyph_end(reply, start);
    }
}

} // namespace

std::vector<std::string> reply_chunks(std::string_view reply) {
    std::vector<std::string> chunks;
    for (const auto& span : spans(reply))
        append_under_ceiling(reply, span.begin, span.end, chunks);
    return chunks;
}

} // namespace aw::smlq_sfw::brain
