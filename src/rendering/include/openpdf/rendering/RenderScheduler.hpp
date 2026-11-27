#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/engine/IPdfDocument.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include <atomic>
#include <condition_variable>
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

class RenderScheduler {
public:
    explicit RenderScheduler(std::shared_ptr<RenderCache> cache, int workerCount = 2);
    ~RenderScheduler();

    RenderScheduler(const RenderScheduler&) = delete;
    RenderScheduler& operator=(const RenderScheduler&) = delete;

    void enqueue(RenderRequest request);
    void cancelDocument(const std::string& documentId);
    void cancelAll();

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

    void workerLoop();

    std::shared_ptr<RenderCache> cache_;
    mutable std::mutex mutex_;
    std::condition_variable cv_;
    std::priority_queue<QueuedJob> queue_;
    std::unordered_set<RenderCacheKey, RenderCacheKeyHash> inFlight_;
    std::vector<std::shared_ptr<std::atomic_bool>> activeFlags_;
    bool stopping_{false};
    uint64_t nextSeq_{0};
    std::vector<std::thread> workers_;
};

} // namespace openpdf::rendering
