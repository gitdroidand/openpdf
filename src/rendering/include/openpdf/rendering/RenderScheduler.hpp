#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/engine/IPdfDocument.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <queue>
#include <thread>
#include <unordered_set>
#include <vector>

namespace openpdf::rendering {

struct RenderRequest {
    RenderCacheKey key;
    std::shared_ptr<engine::IPdfDocument> document;
    engine::RenderOptions options;
    int priority{0}; // Higher = more urgent (visible pages > prefetch)
    std::function<void(const RenderCacheKey&, core::Result<engine::RenderedBitmap>)> onComplete;
};

/// Prioritized, cancellable background renderer.
///
/// Cancellation is scoped to a document and/or an explicit key set. Jobs that
/// are no longer needed are removed from the queue and their in-flight cancel
/// flag is raised; unrelated documents continue rendering.
class RenderScheduler {
public:
    explicit RenderScheduler(std::shared_ptr<RenderCache> cache, int workerCount = 2);
    ~RenderScheduler();

    RenderScheduler(const RenderScheduler&) = delete;
    RenderScheduler& operator=(const RenderScheduler&) = delete;

    void enqueue(RenderRequest request);

    /// Cancels queued and active jobs belonging to `documentId` only.
    void cancelDocument(const std::string& documentId);

    /// Cancels document jobs except the supplied keys. Used when the viewport
    /// moves: obsolete requests are dropped while desired pages keep rendering.
    void cancelDocumentExcept(
        const std::string& documentId,
        const std::unordered_set<RenderCacheKey, RenderCacheKeyHash>& keep,
        bool preserveThumbnails = true);

    /// Cancels one exact rendering request.
    void cancel(const RenderCacheKey& key);

    void cancelAll();

    [[nodiscard]] std::size_t queuedCount() const;
    [[nodiscard]] std::size_t inFlightCount() const;
    [[nodiscard]] bool isInFlight(const RenderCacheKey& key) const;

private:
    struct QueuedJob {
        RenderRequest request;
        std::shared_ptr<std::atomic_bool> cancelled;
        uint64_t sequence{0};

        bool operator<(const QueuedJob& other) const noexcept {
            if (request.priority != other.request.priority) {
                return request.priority < other.request.priority;
            }
            return sequence > other.sequence;
        }
    };

    struct ActiveJob {
        RenderCacheKey key;
        std::shared_ptr<std::atomic_bool> cancelled;
    };

    void workerLoop();
    void removeActiveLocked(const RenderCacheKey& key);
    void removeQueuedLocked(
        const std::string& documentId,
        const std::unordered_set<RenderCacheKey, RenderCacheKeyHash>* keep,
        bool preserveThumbnails = false);

    std::shared_ptr<RenderCache> cache_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::priority_queue<QueuedJob> queue_;
    std::unordered_set<RenderCacheKey, RenderCacheKeyHash> inFlight_;
    std::vector<ActiveJob> activeJobs_;
    bool stopping_{false};
    uint64_t nextSeq_{0};
    std::vector<std::thread> workers_;
};

} // namespace openpdf::rendering
