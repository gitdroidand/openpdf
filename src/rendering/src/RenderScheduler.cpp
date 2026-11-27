#include "openpdf/rendering/RenderScheduler.hpp"
#include <algorithm>

namespace openpdf::rendering {

RenderScheduler::RenderScheduler(std::shared_ptr<RenderCache> cache, int workerCount)
    : cache_(std::move(cache)) {
    const int count = std::max(1, workerCount);
    workers_.reserve(count);
    for (int i = 0; i < count; ++i) {
        workers_.emplace_back(&RenderScheduler::workerLoop, this);
    }
}

RenderScheduler::~RenderScheduler() {
    {
        std::lock_guard lock(mutex_);
        stopping_ = true;
        for (auto& flag : activeFlags_) {
            if (flag) flag->store(true, std::memory_order_relaxed);
        }
    }
    cv_.notify_all();
    for (auto& t : workers_) {
        if (t.joinable()) {
            t.join();
        }
    }
}

void RenderScheduler::enqueue(RenderRequest request) {
    if (!request.document) {
        return;
    }

    if (cache_) {
        if (auto cached = cache_->get(request.key); cached.has_value()) {
            if (request.onComplete) {
                request.onComplete(request.key, *cached);
            }
            return;
        }
    }

    std::lock_guard lock(mutex_);
    if (inFlight_.contains(request.key)) {
        return;
    }
    inFlight_.insert(request.key);
    auto flag = std::make_shared<std::atomic_bool>(false);
    activeFlags_.push_back(flag);
    queue_.push(QueuedJob{std::move(request), std::move(flag), nextSeq_++});
    cv_.notify_one();
}

void RenderScheduler::cancelDocument(const std::string& /*documentId*/) {
    // Active jobs check their cancel flag; full queue filtering can be added if needed.
    std::lock_guard lock(mutex_);
    for (auto& flag : activeFlags_) {
        if (flag) flag->store(true, std::memory_order_relaxed);
    }
}

void RenderScheduler::cancelAll() {
    std::lock_guard lock(mutex_);
    while (!queue_.empty()) {
        queue_.pop();
    }
    inFlight_.clear();
    for (auto& flag : activeFlags_) {
        if (flag) flag->store(true, std::memory_order_relaxed);
    }
    activeFlags_.clear();
}

void RenderScheduler::workerLoop() {
    while (true) {
        QueuedJob job;
        {
            std::unique_lock lock(mutex_);
            cv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_ && queue_.empty()) {
                return;
            }
            job = queue_.top();
            queue_.pop();
        }

        if (job.cancelled && job.cancelled->load(std::memory_order_relaxed)) {
            std::lock_guard lock(mutex_);
            inFlight_.erase(job.request.key);
            continue;
        }

        auto pageRes = job.request.document->page(job.request.key.pageIndex);
        if (!pageRes.has_value()) {
            {
                std::lock_guard lock(mutex_);
                inFlight_.erase(job.request.key);
            }
            if (job.request.onComplete) {
                job.request.onComplete(job.request.key, std::unexpected(pageRes.error()));
            }
            continue;
        }

        auto renderRes = (*pageRes)->render(job.request.options, job.cancelled.get());
        {
            std::lock_guard lock(mutex_);
            inFlight_.erase(job.request.key);
        }

        if (renderRes.has_value() && cache_) {
            cache_->put(job.request.key, *renderRes);
        }

        if (job.request.onComplete) {
            job.request.onComplete(job.request.key, std::move(renderRes));
        }
    }
}

} // namespace openpdf::rendering
