/** @file description_cache.hpp DescriptionCache — the bounded digest-keyed store of descriptions, and the key an
    image is stored under */

#ifndef INFRA_LLM_DESCRIPTION_CACHE_HPP
#define INFRA_LLM_DESCRIPTION_CACHE_HPP

/* Private to infra/llm. Why it exists at all: the same sticker is sent many times and to many chats, and a
   description is the most expensive thing the seeing path does — one forward pass of the image through the projector.
   The key is a digest of the model, the describer prompt and the bytes, so the store never holds the image itself, and
   a changed prompt or model is a different key rather than a stale answer. A store of its own, not Hearing's: the two
   bounds are tuned for different payloads, and the transcript cache's identity has no prompt. */

#include "core/media/imedia.hpp"

#include <cstddef>
#include <list>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace aw::smlq_sfw::infra::llm {

/* The key one image is stored under: the SHA-256 of `model`, a separator byte, `prompt`, a separator byte and
    `bytes`, hex-encoded. The model and the prompt are hashed in because a config change swaps the projector or the
    question for a different one, and a cached text must not outlive either; the digest is also all a log line may
    name, never the bytes. */
[[nodiscard]] std::string description_cache_key(std::string_view model, std::string_view prompt,
                                                std::string_view bytes);

/* 1,000 descriptions or 64 MiB of the images they stand for, oldest evicted first. An entry costs the image it was
    made from, so the byte bound says how much image the cache stands for — counting only the text, a kilobyte per
    description, would leave the byte bound unreachable behind the entry bound. Thread-safe by its own mutex:
    describe coroutines run on pool threads. */
class DescriptionCache {
public:
    static constexpr std::size_t kMaxEntries = 1'000;
    static constexpr std::size_t kMaxBytes = std::size_t{64} << 20;

    /* The description stored under `key`, or nothing. A hit does not refresh the entry: eviction is by age, not by use. */
    [[nodiscard]] std::optional<core::media::ImageDescription> find(const std::string& key) const;

    /* Stores `description` as the newest entry for `key`, then evicts the oldest until both bounds hold. An entry
       whose image is bigger than the whole cache is not stored — it would evict everything and still not fit. */
    void put(const std::string& key, core::media::ImageDescription description, std::size_t image_bytes);

    [[nodiscard]] std::size_t size() const;
    [[nodiscard]] std::size_t bytes() const;

private:
    struct Entry {
        core::media::ImageDescription description;
        std::size_t cost = 0;
    };

    void erase_oldest();

    /* Insertion order, oldest at the front: the entry a bound is about to cross is the one at the front. */
    std::list<std::string> order_;
    std::unordered_map<std::string, std::pair<Entry, std::list<std::string>::iterator>> entries_;
    std::size_t bytes_ = 0;
    mutable std::mutex mutex_;
};

} // namespace aw::smlq_sfw::infra::llm

#endif // INFRA_LLM_DESCRIPTION_CACHE_HPP
