/** @file description_cache.cpp the digest key of the model, the prompt and the bytes; the FIFO store under its two
    bounds */

#include "description_cache.hpp"

#include "sha256/sha256.hpp"

#include <cstddef>
#include <iterator>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace aw::smlq_sfw::infra::llm {

/* The one place a hash is taken. Each field is followed by a separator byte, so no two tuples of pieces can spell
    the same material. */
std::string description_cache_key(std::string_view model, std::string_view prompt, std::string_view bytes) {
    std::string material;
    material.reserve(model.size() + prompt.size() + bytes.size() + 2);
    material.append(model);
    material.push_back('\0');
    material.append(prompt);
    material.push_back('\0');
    material.append(bytes);
    return shared::sha256_hex(material);
}

std::optional<core::media::ImageDescription> DescriptionCache::find(const std::string& key) const {
    std::scoped_lock lock(mutex_);
    const auto found = entries_.find(key);
    if (found == entries_.end()) return std::nullopt;
    return found->second.first.description;
}

void DescriptionCache::put(const std::string& key, core::media::ImageDescription description, std::size_t image_bytes) {
    /* The image an entry stands for plus the text it holds: both are what the cache costs the process, and the image
       is the only part that can approach the byte bound on its own. */
    const auto cost = image_bytes + description.text.size();
    std::scoped_lock lock(mutex_);
    if (cost > kMaxBytes) return;
    if (const auto found = entries_.find(key); found != entries_.end()) {
        bytes_ -= found->second.first.cost;
        order_.erase(found->second.second);
        entries_.erase(found);
    }
    order_.push_back(key);
    entries_.emplace(key, std::pair{Entry{std::move(description), cost}, std::prev(order_.end())});
    bytes_ += cost;
    while (entries_.size() > kMaxEntries || bytes_ > kMaxBytes)
        erase_oldest();
}

std::size_t DescriptionCache::size() const {
    std::scoped_lock lock(mutex_);
    return entries_.size();
}

std::size_t DescriptionCache::bytes() const {
    std::scoped_lock lock(mutex_);
    return bytes_;
}

void DescriptionCache::erase_oldest() {
    const auto oldest = order_.begin();
    const auto found = entries_.find(*oldest);
    if (found != entries_.end()) {
        bytes_ -= found->second.first.cost;
        entries_.erase(found);
    }
    order_.erase(oldest);
}

} // namespace aw::smlq_sfw::infra::llm
