#pragma once

#include "openpdf/core/Types.hpp"
#include "openpdf/engine/RenderTypes.hpp"
#include <cstddef>
#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>

namespace openpdf::rendering {

struct RenderCacheKey {
    std::string documentId;
    core::PageIndex pageIndex{0};
    int scalePercent{100};
    int dprPercent{100};
    core::Rotation rotation{core::Rotation::Deg0};
    core::ReadingBackground background{core::ReadingBackground::Light};
    bool isThumbnail{false};

    bool operator==(const RenderCacheKey& other) const noexcept = default;
};

struct RenderCacheKeyHash {
    std::size_t operator()(const RenderCacheKey& k) const noexcept;
};

/// Thread-safe, memory-bounded LRU cache of rendered page bitmaps.
///
/// Bitmaps are stored behind shared pointers. `getShared()` is the preferred
/// accessor for painting code because it avoids copying the pixel buffer;
/// `get()` is retained for callers that need an owned value.
class RenderCache {
public:
    explicit RenderCache(std::size_t maxMemoryBytes = 256 * 1024 * 1024);

    void setMaxMemoryBytes(std::size_t maxBytes);
    [[nodiscard]] std::size_t maxMemoryBytes() const;
    [[nodiscard]] std::size_t currentMemoryBytes() const;
    [[nodiscard]] std::size_t entryCount() const;

    [[nodiscard]] std::optional<engine::RenderedBitmap> get(const RenderCacheKey& key);
    [[nodiscard]] std::shared_ptr<const engine::RenderedBitmap> getShared(const RenderCacheKey& key);
    void put(const RenderCacheKey& key, engine::RenderedBitmap bitmap);
    void putShared(const RenderCacheKey& key, std::shared_ptr<const engine::RenderedBitmap> bitmap);

    void invalidateDocument(const std::string& documentId);
    void invalidatePage(const std::string& documentId, core::PageIndex pageIndex);
    void clear();

private:
    struct CacheEntry {
        RenderCacheKey key;
        std::shared_ptr<const engine::RenderedBitmap> bitmap;
        std::size_t bytes{0};
    };

    void evictIfNeeded();
    void eraseLocked(std::list<CacheEntry>::iterator it);

    mutable std::mutex mutex_;
    std::size_t maxMemoryBytes_;
    std::size_t currentMemoryBytes_{0};
    std::list<CacheEntry> lruList_;
    std::unordered_map<RenderCacheKey, std::list<CacheEntry>::iterator, RenderCacheKeyHash> index_;
};

} // namespace openpdf::rendering
