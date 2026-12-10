/** @file transcript_cache.hpp TranscriptCache — the bounded digest-keyed store of transcripts, and the key a note
    is stored under */

#ifndef INFRA_SPEECH_TRANSCRIPT_CACHE_HPP
#define INFRA_SPEECH_TRANSCRIPT_CACHE_HPP

/* Private to infra/speech. Why it exists at all: a voice note is transcribed once and answered once, but the same note
   can be re-read — a retried turn, a deferred one, the same file forwarded back — and a transcription is the most
   expensive thing the hearing path does. The key is a digest of the model and the bytes, so the store never holds the
   audio itself. */

#include "core/media/imedia.hpp"

#include <cstddef>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace aw::smlq_sfw::infra::speech {

/* The key one note is stored under: the SHA-256 of `model` and `bytes`, hex-encoded. The model is hashed in because a
   config change swaps the service's transcript for a different one, and a cached text must not outlive the model that
   produced it; the digest is also all a log line may name, never the bytes. */
[[nodiscard]] std::string transcript_cache_key(std::string_view model, std::string_view bytes);

/* 1,000 transcripts or 64 MiB of the audio they stand for, oldest evicted first. An entry costs the audio it was made
   from, so the byte bound says how much audio the cache stands for — counting only the text, a few hundred bytes per
   note, would leave the byte bound unreachable behind the entry bound. Thread-safe by its own mutex: transcribe
   coroutines run on pool threads. */
class TranscriptCache {
public:
    static constexpr std::size_t kMaxEntries = 1'000;
    static constexpr std::size_t kMaxBytes = std::size_t{64} << 20;

    /* The text stored under `key`, or nothing. A hit does not refresh the entry: eviction is by age, not by use. */
    [[nodiscard]] std::optional<core::media::Transcript> find(const std::string& key);

    /* Stores `transcript` as the newest entry for `key`, then evicts the oldest until both bounds hold. An entry whose
       audio is bigger than the whole cache is not stored — it would evict everything and still not fit. */
    void put(const std::string& key, core::media::Transcript transcript, std::size_t audio_bytes);

    [[nodiscard]] std::size_t size() const;
    [[nodiscard]] std::size_t bytes() const;

private:
    struct Entry {
        core::media::Transcript transcript;
        std::size_t cost = 0;
    };

    void erase_oldest();

    /* Insertion order, oldest at the front: the entry a bound is about to cross is the one at the front. */
    std::list<std::string> order_;
    std::unordered_map<std::string, std::pair<Entry, std::list<std::string>::iterator>> entries_;
    std::size_t bytes_ = 0;
    mutable std::mutex mutex_;
};

} // namespace aw::smlq_sfw::infra::speech

#endif // INFRA_SPEECH_TRANSCRIPT_CACHE_HPP
