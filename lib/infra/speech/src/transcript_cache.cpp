/** @file transcript_cache.cpp SHA-256 of the model and the bytes; the FIFO store under its two bounds */

#include "transcript_cache.hpp"

#include "sha256.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::infra::speech {
namespace {

/* The one place a hash is taken. The model goes in first with a separator byte, so ("ab", "c") and ("a", "bc") are
   different keys. */
[[nodiscard]] std::array<std::uint8_t, 32> sha256(std::string_view model, std::string_view bytes) {
    Sha256 hasher;
    hasher.update(model);
    hasher.update(std::string_view{"\0", 1});
    hasher.update(bytes);
    return hasher.finish();
}

std::string hex(const std::array<std::uint8_t, 32>& digest) {
    constexpr std::array<char, 16> kDigits{'0', '1', '2', '3', '4', '5', '6', '7',
                                           '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'};
    std::string text;
    text.reserve(digest.size() * 2);
    for (const auto byte : digest) {
        text.push_back(kDigits.at(byte >> 4U));
        text.push_back(kDigits.at(byte & 0x0fU));
    }
    return text;
}

} // namespace

std::string transcript_cache_key(std::string_view model, std::string_view bytes) {
    return hex(sha256(model, bytes));
}

std::optional<core::media::Transcript> TranscriptCache::find(const std::string& key) {
    std::scoped_lock lock(mutex_);
    const auto found = entries_.find(key);
    if (found == entries_.end()) return std::nullopt;
    return found->second.first.transcript;
}

void TranscriptCache::put(const std::string& key, core::media::Transcript transcript, std::size_t audio_bytes) {
    /* The audio an entry stands for plus the text it holds: both are what the cache costs the process, and the audio is
       the only part that can approach the byte bound on its own. */
    const auto cost = audio_bytes + transcript.text.size();
    std::scoped_lock lock(mutex_);
    if (cost > kMaxBytes) return;
    if (const auto found = entries_.find(key); found != entries_.end()) {
        bytes_ -= found->second.first.cost;
        order_.erase(found->second.second);
        entries_.erase(found);
    }
    order_.push_back(key);
    entries_.emplace(key, std::pair{Entry{std::move(transcript), cost}, std::prev(order_.end())});
    bytes_ += cost;
    while (entries_.size() > kMaxEntries || bytes_ > kMaxBytes)
        erase_oldest();
}

std::size_t TranscriptCache::size() const {
    std::scoped_lock lock(mutex_);
    return entries_.size();
}

std::size_t TranscriptCache::bytes() const {
    std::scoped_lock lock(mutex_);
    return bytes_;
}

void TranscriptCache::erase_oldest() {
    const auto oldest = order_.begin();
    const auto found = entries_.find(*oldest);
    if (found != entries_.end()) {
        bytes_ -= found->second.first.cost;
        entries_.erase(found);
    }
    order_.erase(oldest);
}

} // namespace aw::smlq_sfw::infra::speech
