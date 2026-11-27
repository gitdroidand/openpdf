#include "openpdf/rendering/RenderCache.hpp"
#include <functional>

namespace openpdf::rendering {

std::size_t RenderCacheKeyHash::operator()(const RenderCacheKey& k) const noexcept {
    std::size_t h = std::hash<std::string>{}(k.documentId);
    h ^= std::hash<int>{}(k.pageIndex) + 0x9e3779b9 + (h << 6) + (h >> 2);
    h ^= std::hash<int>{}(k.scalePercent) + 0x9e3779b9 + (h << 6) + (h >> 2);
    h ^= std::hash<int>{}(k.dprPercent) + 0x9e3779b9 + (h << 6) + (h >> 2);
    h ^= std::hash<int>{}(static_cast<int>(k.rotation)) + 0x9e3779b9 + (h << 6) + (h >> 2);
    h ^= std::hash<int>{}(static_cast<int>(k.background)) + 0x9e3779b9 + (h << 6) + (h >> 2);
    h ^= std::hash<bool>{}(k.isThumbnail) + 0x9e3779b9 + (h << 6) + (h >> 2);
    return h;
}

RenderCache::RenderCache(std::size_t maxMemoryBytes)
    : maxMemoryBytes_(maxMemoryBytes) {}

void RenderCache::setMaxMemoryBytes(std::size_t maxBytes) {
    std::lock_guard lock(mutex_);
    maxMemoryBytes_ = maxBytes;
    evictIfNeeded();
}

std::size_t RenderCache::maxMemoryBytes() const noexcept {
    std::lock_guard lock(mutex_);
    return maxMemoryBytes_;
}

std::size_t RenderCache::currentMemoryBytes() const noexcept {
    std::lock_guard lock(mutex_);
    return currentMemoryBytes_;
}

std::size_t RenderCache::entryCount() const noexcept {
    std::lock_guard lock(mutex_);
    return lruList_.size();
}

std::optional<engine::RenderedBitmap> RenderCache::get(const RenderCacheKey& key) {
    std::lock_guard lock(mutex_);
    auto it = index_.find(key);
    if (it == index_.end()) {
        return std::nullopt;
    }
    lruList_.splice(lruList_.begin(), lruList_, it->second);
    return it->second->bitmap;
}

void RenderCache::put(const RenderCacheKey& key, engine::RenderedBitmap bitmap) {
    const std::size_t bytes = bitmap.pixels.size();
    if (bytes == 0 || bytes > maxMemoryBytes_) {
        return;
    }

    std::lock_guard lock(mutex_);
    if (auto it = index_.find(key); it != index_.end()) {
        currentMemoryBytes_ -= it->second->bytes;
        lruList_.erase(it->second);
        index_.erase(it);
    }

    lruList_.push_front(CacheEntry{key, std::move(bitmap), bytes});
    index_[key] = lruList_.begin();
    currentMemoryBytes_ += bytes;
    evictIfNeeded();
}

void RenderCache::invalidateDocument(const std::string& documentId) {
    std::lock_guard lock(mutex_);
    for (auto it = lruList_.begin(); it != lruList_.end();) {
        if (it->key.documentId == documentId) {
            currentMemoryBytes_ -= it->bytes;
            index_.erase(it->key);
            it = lruList_.erase(it);
        } else {
            ++it;
        }
    }
}

void RenderCache::clear() {
    std::lock_guard lock(mutex_);
    lruList_.clear();
    index_.clear();
    currentMemoryBytes_ = 0;
}

void RenderCache::evictIfNeeded() {
    while (currentMemoryBytes_ > maxMemoryBytes_ && !lruList_.empty()) {
        auto last = std::prev(lruList_.end());
        currentMemoryBytes_ -= last->bytes;
        index_.erase(last->key);
        lruList_.erase(last);
    }
}

} // namespace openpdf::rendering
