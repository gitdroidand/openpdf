#include "openpdf/rendering/RenderScheduler.hpp"
#include <algorithm>
#include <utility>

namespace openpdf::rendering {

RenderScheduler::RenderScheduler(std::shared_ptr<RenderCache> cache, int workerCount)
    : cache_(std::move(cache)) {
    const int count = std::max(1, workerCount);
    workers_.reserve(static_cast<std::size_t>(count));
    for (int i = 0; i < count; ++i) {
        workers_.emplace_back(&RenderScheduler::workerLoop, this);
    }
}

RenderScheduler::~RenderScheduler() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        while (!queue_.empty()) {
            const auto& job = queue_.top();
            if (job.cancelled) {
                job.cancelled->store(true, std::memory_order_relaxed);
            }
            queue_.pop();
        }
        for (auto& job : activeJobs_) {
            if (job.cancelled) {
                job.cancelled->store(true, std::memory_order_relaxed);
            }
        }
        activeJobs_.clear();
        inFlight_.clear();
    }
    cv_.notify_all();
    for (auto& worker : workers_) {
        if (worker.joinable()) {
            worker.join();
        }
    }
}

void RenderScheduler::enqueue(RenderRequest request) {
    if (!request.document) {
        return;
    }

    if (cache_) {
        if (auto cached = cache_->getShared(request.key); cached) {
            if (request.onComplete) {
                request.onComplete(request.key, *cached);
            }
            return;
        }
    }

    {
        std::lock_guard lock(mutex_);
        if (stopping_ || inFlight_.contains(request.key)) {
            return;
        }
        inFlight_.insert(request.key);
        auto flag = std::make_shared<std::atomic_bool>(false);
        queue_.push(QueuedJob{std::move(request), std::move(flag), nextSeq_++});
    }
    cv_.notify_one();
}

void RenderScheduler::cancelDocument(const std::string& documentId) {
    std::lock_guard lock(mutex_);
    for (auto& job : activeJobs_) {
        if (job.key.documentId == documentId && job.cancelled) {
            job.cancelled->store(true, std::memory_order_relaxed);
        }
    }
    activeJobs_.erase(
        std::remove_if(activeJobs_.begin(), activeJobs_.end(),
            [&](const ActiveJob& job) { return job.key.documentId == documentId; }),
        activeJobs_.end());
    removeQueuedLocked(documentId, nullptr);
}

void RenderScheduler::cancelDocumentExcept(
    const std::string& documentId,
    const std::unordered_set<RenderCacheKey, RenderCacheKeyHash>& keep,
    bool preserveThumbnails) {
    std::lock_guard lock(mutex_);
    auto obsolete = [&](const RenderCacheKey& key) {
        return key.documentId == documentId && !keep.contains(key) &&
               !(preserveThumbnails && key.isThumbnail);
    };
    for (auto& job : activeJobs_) {
        if (obsolete(job.key) && job.cancelled) {
            job.cancelled->store(true, std::memory_order_relaxed);
        }
    }
    activeJobs_.erase(
        std::remove_if(activeJobs_.begin(), activeJobs_.end(),
            [&](const ActiveJob& job) { return obsolete(job.key); }),
        activeJobs_.end());
    removeQueuedLocked(documentId, &keep, preserveThumbnails);
}

void RenderScheduler::cancel(const RenderCacheKey& key) {
    std::lock_guard lock(mutex_);
    for (auto& job : activeJobs_) {
        if (job.key == key && job.cancelled) {
            job.cancelled->store(true, std::memory_order_relaxed);
        }
    }
    activeJobs_.erase(
        std::remove_if(activeJobs_.begin(), activeJobs_.end(),
            [&](const ActiveJob& job) { return job.key == key; }),
        activeJobs_.end());

    std::vector<QueuedJob> kept;
    kept.reserve(queue_.size());
    while (!queue_.empty()) {
        QueuedJob job = queue_.top();
        queue_.pop();
        if (job.request.key == key) {
            if (job.cancelled) job.cancelled->store(true, std::memory_order_relaxed);
            inFlight_.erase(job.request.key);
        } else {
            kept.push_back(std::move(job));
        }
    }
    for (auto& job : kept) {
        queue_.push(std::move(job));
    }
}

void RenderScheduler::cancelAll() {
    std::lock_guard lock(mutex_);
    while (!queue_.empty()) {
        const auto& job = queue_.top();
        if (job.cancelled) job.cancelled->store(true, std::memory_order_relaxed);
        queue_.pop();
    }
    for (auto& job : activeJobs_) {
        if (job.cancelled) job.cancelled->store(true, std::memory_order_relaxed);
    }
    activeJobs_.clear();
    inFlight_.clear();
}

std::size_t RenderScheduler::queuedCount() const {
    std::lock_guard lock(mutex_);
    return queue_.size();
}

std::size_t RenderScheduler::inFlightCount() const {
    std::lock_guard lock(mutex_);
    return inFlight_.size();
}

bool RenderScheduler::isInFlight(const RenderCacheKey& key) const {
    std::lock_guard lock(mutex_);
    return inFlight_.contains(key);
}

void RenderScheduler::removeQueuedLocked(
    const std::string& documentId,
    const std::unordered_set<RenderCacheKey, RenderCacheKeyHash>* keep,
    bool preserveThumbnails) {
    std::vector<QueuedJob> retained;
    retained.reserve(queue_.size());
    while (!queue_.empty()) {
        QueuedJob job = queue_.top();
        queue_.pop();
        const bool matchesDocument = job.request.key.documentId == documentId;
        const bool keepJob = (keep && keep->contains(job.request.key)) ||
                             (preserveThumbnails && job.request.key.isThumbnail);
        if (matchesDocument && !keepJob) {
            if (job.cancelled) job.cancelled->store(true, std::memory_order_relaxed);
            inFlight_.erase(job.request.key);
        } else {
            retained.push_back(std::move(job));
        }
    }
    for (auto& job : retained) {
        queue_.push(std::move(job));
    }
}

void RenderScheduler::removeActiveLocked(const RenderCacheKey& key) {
    activeJobs_.erase(
        std::remove_if(activeJobs_.begin(), activeJobs_.end(),
            [&](const ActiveJob& job) { return job.key == key; }),
        activeJobs_.end());
}

void RenderScheduler::workerLoop() {
    while (true) {
        QueuedJob job;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_) {
                return;
            }
            job = queue_.top();
            queue_.pop();
            if (job.cancelled && job.cancelled->load(std::memory_order_relaxed)) {
                inFlight_.erase(job.request.key);
                continue;
            }
            activeJobs_.push_back(ActiveJob{job.request.key, job.cancelled});
        }

        auto pageResult = job.request.document->page(job.request.key.pageIndex);
        core::Result<engine::RenderedBitmap> renderResult = std::unexpected(
            core::Error::make(core::ErrorCode::Unknown, "Render did not start"));

        if (!pageResult.has_value()) {
            renderResult = std::unexpected(pageResult.error());
        } else {
            renderResult = (*pageResult)->render(job.request.options, job.cancelled.get());
        }

        const bool cancelled =
            job.cancelled && job.cancelled->load(std::memory_order_relaxed);
        {
            std::lock_guard lock(mutex_);
            inFlight_.erase(job.request.key);
            removeActiveLocked(job.request.key);
        }

        if (!cancelled && renderResult.has_value()) {
            auto bitmap = std::make_shared<const engine::RenderedBitmap>(std::move(*renderResult));
            if (cache_) {
                cache_->putShared(job.request.key, bitmap);
            }
            if (job.request.onComplete) {
                job.request.onComplete(job.request.key, *bitmap);
            }
            continue;
        }

        if (!cancelled && job.request.onComplete) {
            job.request.onComplete(job.request.key, std::move(renderResult));
        }
    }
}

} // namespace openpdf::rendering
