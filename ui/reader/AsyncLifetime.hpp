#pragma once

#include <QMetaObject>
#include <functional>
#include <memory>
#include <mutex>

namespace openpdf::ui {

/// Guards queued UI callbacks from background render workers.
///
/// The owner sets `alive = false` in its destructor while holding the mutex.
/// Callbacks either observe the false flag, or post an event before the
/// destructor can take the mutex. In the latter case Qt removes the posted
/// event when the QObject is destroyed.
struct AsyncLifetime {
    std::mutex mutex;
    bool alive{true};
};

using AsyncLifetimePtr = std::shared_ptr<AsyncLifetime>;

inline bool postIfAlive(
    const AsyncLifetimePtr& lifetime,
    QObject* target,
    std::function<void()> callback) {
    if (!lifetime || !target) return false;
    std::lock_guard lock(lifetime->mutex);
    if (!lifetime->alive) return false;
    QMetaObject::invokeMethod(target, std::move(callback), Qt::QueuedConnection);
    return true;
}

} // namespace openpdf::ui
