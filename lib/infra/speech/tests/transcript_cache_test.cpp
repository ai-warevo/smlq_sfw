/** @file transcript_cache_test.cpp the digest key and the store's two bounds: oldest evicted first, and an entry
    bigger than the whole cache is not stored */

#include "transcript_cache.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <string>

namespace aw::smlq_sfw::infra::speech {
namespace {

core::media::Transcript transcript(std::string text) {
    return core::media::Transcript{.text = std::move(text), .language = {}};
}

/* The text stored under `key`. The one unchecked deref in this file: each caller checks the entry exists before it asks
   for the text, and a helper keeps the assertion of one case out of every line. */
std::string text_under(TranscriptCache& cache, const std::string& key) {
    const auto found = cache.find(key);
    // NOLINTNEXTLINE(bugprone-unchecked-optional-access) — the caller asserted the entry exists
    return found.has_value() ? found->text : std::string{};
}

} // namespace

/* The model is hashed in with the bytes: a config change must not keep answering with the previous model's text, and
   the separator byte is what makes ("ab", "c") and ("a", "bc") different keys. */
TEST_CASE("speech: a transcript's key is the digest of the model and the bytes", "[speech][cache]") {
    const auto key = transcript_cache_key("whisper-test", "voice-bytes");
    REQUIRE(key.size() == 64);
    CHECK(key == transcript_cache_key("whisper-test", "voice-bytes"));
    CHECK(key != transcript_cache_key("whisper-test", "other-bytes"));
    CHECK(key != transcript_cache_key("another-model", "voice-bytes"));
    CHECK(key != transcript_cache_key("whisper-tes", "tvoice-bytes"));
    /* Lowercase hex, the way every digest in this tree is written. */
    CHECK(key.find_first_not_of("0123456789abcdef") == std::string::npos);
}

TEST_CASE("speech: the transcript cache holds a hit until its bounds evict it", "[speech][cache]") {
    TranscriptCache cache;
    cache.put("first", transcript("one"), 0);
    REQUIRE(cache.size() == 1);
    REQUIRE(cache.find("first").has_value());
    CHECK(text_under(cache, "first") == "one");
    CHECK_FALSE(cache.find("second").has_value());

    SECTION("a second put of one key replaces it and is counted once") {
        cache.put("first", transcript("updated"), 0);
        CHECK(cache.size() == 1);
        CHECK(text_under(cache, "first") == "updated");
        CHECK(cache.bytes() == std::string{"updated"}.size());
    }

    SECTION("the entry bound evicts the oldest first") {
        /* A thousand entries of one byte each: the cache keeps the newest thousand and drops the front. */
        for (std::size_t i = 0; i < TranscriptCache::kMaxEntries; ++i)
            cache.put("k" + std::to_string(i), transcript("x"), 0);
        CHECK(cache.size() == TranscriptCache::kMaxEntries);
        cache.put("newest", transcript("x"), 0);
        CHECK(cache.size() == TranscriptCache::kMaxEntries);
        CHECK(cache.find("k0").has_value() == false);
        CHECK(cache.find("k1").has_value());
        CHECK(cache.find("newest").has_value());
    }

    SECTION("the byte bound covers the audio an entry stands for") {
        constexpr std::size_t kFortyMiB = std::size_t{40} << 20;
        TranscriptCache notes;
        notes.put("a", transcript(""), kFortyMiB);
        CHECK(notes.bytes() == kFortyMiB);
        /* Two 40 MiB notes are 80 MiB: the oldest goes as the second arrives, because the bound is 64. */
        notes.put("b", transcript(""), kFortyMiB);
        CHECK(notes.size() == 1);
        CHECK_FALSE(notes.find("a").has_value());
        CHECK(notes.find("b").has_value());
        CHECK(notes.bytes() == kFortyMiB);
        /* An entry whose audio is bigger than the whole cache would evict everything and still not fit. */
        notes.put("huge", transcript(""), TranscriptCache::kMaxBytes + 1);
        CHECK(notes.size() == 1);
        CHECK_FALSE(notes.find("huge").has_value());
    }
}

} // namespace aw::smlq_sfw::infra::speech
