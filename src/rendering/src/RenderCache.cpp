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

std::size_t RenderCache::maxMemoryBytes() const {
    std::lock_guard lock(mutex_);
    return maxMemoryBytes_;
}

std::size_t RenderCache::currentMemoryBytes() const {
    std::lock_guard lock(mutex_);
    return currentMemoryBytes_;
}

std::size_t RenderCache::entryCount() const {
    std::lock_guard lock(mutex_);
    return lruList_.size();
}

std::optional<engine::RenderedBitmap> RenderCache::get(const RenderCacheKey& key) {
    const auto shared = getShared(key);
    if (!shared) {
        return std::nullopt;
    }
    return *shared;
}

std::shared_ptr<const engine::RenderedBitmap> RenderCache::getShared(const RenderCacheKey& key) {
    std::lock_guard lock(mutex_);
    auto it = index_.find(key);
    if (it == index_.end()) {
        return nullptr;
    }
    lruList_.splice(lruList_.begin(), lruList_, it->second);
    return it->second->bitmap;
}

void RenderCache::put(const RenderCacheKey& key, engine::RenderedBitmap bitmap) {
    putShared(key, std::make_shared<const engine::RenderedBitmap>(std::move(bitmap)));
}

void RenderCache::putShared(
    const RenderCacheKey& key,
    std::shared_ptr<const engine::RenderedBitmap> bitmap) {
    if (!bitmap) {
        return;
    }
    const std::size_t bytes = bitmap->pixels.size();
    if (bytes == 0) {
        return;
    }

    std::lock_guard lock(mutex_);
    // Oversized entries are never retained: inserting them would evict the
    // entire working set and still exceed the budget.
    if (bytes > maxMemoryBytes_) {
        return;
    }

    if (auto it = index_.find(key); it != index_.end()) {
        eraseLocked(it->second);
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

void RenderCache::invalidatePage(const std::string& documentId, core::PageIndex pageIndex) {
    std::lock_guard lock(mutex_);
    for (auto it = lruList_.begin(); it != lruList_.end();) {
        if (it->key.documentId == documentId && it->key.pageIndex == pageIndex) {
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

void RenderCache::eraseLocked(std::list<CacheEntry>::iterator it) {
    currentMemoryBytes_ -= it->bytes;
    index_.erase(it->key);
    lruList_.erase(it);
}

void RenderCache::evictIfNeeded() {
    while (currentMemoryBytes_ > maxMemoryBytes_ && !lruList_.empty()) {
        eraseLocked(std::prev(lruList_.end()));
    }
}

} // namespace openpdf::rendering
