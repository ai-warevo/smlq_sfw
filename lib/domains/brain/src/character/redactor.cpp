/** @file redactor.cpp redact_personality_text: the four patterns that never reach storage or the prompt */

/* GCC 15.2's -Wmaybe-uninitialized misreads the libstdc++ regex NFA's own std::function moves inside <regex>; the
   CI's gcc-15 preset builds that compiler with -Werror. GCC 15.3 fixed the false positive, so the pragma covers
   this file — the regex instantiations reach the callers too — and goes away once the CI image's g++ is past 15.2.
   It precedes the includes because GCC attributes the warning to the header text it inlines from. */
#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmaybe-uninitialized"
#endif

#include "brain/personality.hpp"

#include <regex>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::brain {

namespace {

constexpr std::string_view kMarker = "[redacted]";

/* The patterns match UTF-8 bytes and every one of them is ASCII, so none can match inside a Russian word. A URL
   carrying credentials goes first: the e-mail rule would otherwise redact only its `pass@host` part and leave the
   user name in the text. Each is a function-local static, so it is built once and shared by every pass. */
const std::regex& url_with_userinfo() {
    static const std::regex pattern{R"([A-Za-z][A-Za-z0-9+.\-]*://[^\s/@]+@[^\s]*)"};
    return pattern;
}

/* A domain needs a dot: `a@b` in prose is not necessarily an address, and a wrong redaction only costs a word. */
const std::regex& email_address() {
    static const std::regex pattern{R"([A-Za-z0-9._%+\-]+@[A-Za-z0-9\-]+(?:\.[A-Za-z0-9\-]+)+)"};
    return pattern;
}

/* A token is a long run of URL-safe characters: an API key, a session id, a hash. 32 is short enough to catch a
   `sk-…`/`ghp_…` key and long enough that a Russian word (non-ASCII bytes) or an ordinary English one never
   matches. */
const std::regex& opaque_token() {
    static const std::regex pattern{R"([A-Za-z0-9_\-]{32,})"};
    return pattern;
}

/* The two phone shapes in use: Russian `+7`/`8` with any usual separators, and the international `+` form. Both are
   anchored on the country prefix, so an amount like `1 000 000` is not a phone number. */
const std::regex& phone_number() {
    static const std::regex pattern{
        R"((?:\+7|8)[\s\-]*(?:\([0-9]{3}\)|[0-9]{3})[\s\-]*[0-9]{3}[\s\-]*[0-9]{2}[\s\-]*[0-9]{2})"};
    return pattern;
}

const std::regex& international_number() {
    static const std::regex pattern{R"(\+[0-9][0-9\s\-()]{8,17}[0-9])"};
    return pattern;
}

/* One pass of one pattern over the whole text, rebuilt in place: every match becomes the marker and the count is
   what went, so the caller's total is the sum of the passes. */
std::size_t redact_matches(std::string& text, const std::regex& pattern) {
    std::string redacted;
    redacted.reserve(text.size());
    std::size_t removed = 0;
    std::size_t copied = 0;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), pattern); it != std::sregex_iterator(); ++it) {
        const auto& match = *it;
        const auto start = static_cast<std::size_t>(match.position());
        redacted.append(std::string_view{text}.substr(copied, start - copied)).append(kMarker);
        copied = start + static_cast<std::size_t>(match.length());
        ++removed;
    }
    if (removed == 0) return 0;
    redacted.append(std::string_view{text}.substr(copied));
    text = std::move(redacted);
    return removed;
}

} // namespace

RedactionResult redact_personality_text(std::string_view text) {
    std::string redacted{text};
    std::size_t removed = 0;
    removed += redact_matches(redacted, url_with_userinfo());
    removed += redact_matches(redacted, email_address());
    removed += redact_matches(redacted, opaque_token());
    removed += redact_matches(redacted, phone_number());
    removed += redact_matches(redacted, international_number());
    return RedactionResult{.text = std::move(redacted), .removed = removed};
}

std::size_t redact_profile(core::PersonalityProfile& profile) {
    auto prompt = redact_personality_text(profile.version.system_prompt);
    std::size_t removed = prompt.removed;
    profile.version.system_prompt = std::move(prompt.text);
    for (auto& example : profile.examples) {
        auto cleaned = redact_personality_text(example.text);
        removed += cleaned.removed;
        example.text = std::move(cleaned.text);
    }
    return removed;
}

} // namespace aw::smlq_sfw::brain

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic pop
#endif
