#pragma once

#include "openpdf/domain/DocumentStructures.hpp"
#include "openpdf/engine/IPdfDocument.hpp"
#include <QFuture>
#include <QObject>
#include <QString>
#include <atomic>
#include <memory>
#include <vector>

namespace openpdf::ui {

/// Executes document text search on a background thread.
///
/// Results are delivered page by page so the UI can populate incrementally.
/// Every search owns a cancellation flag and a generation number; stale
/// results and completion signals are suppressed after a new search or a
/// document change. The controller waits for the active task in its
/// destructor, so worker code can safely reference `this` for queued
/// callbacks while the object is alive.
class SearchController : public QObject {
    Q_OBJECT
public:
    explicit SearchController(QObject* parent = nullptr);
    ~SearchController() override;

    void setDocument(std::shared_ptr<engine::IPdfDocument> document);
    void clearDocument();

    void start(const QString& query, bool caseSensitive, bool wholeWord = false);
    void cancel();

    [[nodiscard]] bool isSearching() const noexcept { return searching_.load(std::memory_order_relaxed); }

signals:
    void resultsBatch(const std::vector<domain::SearchResult>& results);
    void finished(int totalResults, bool cancelled);
    void failed(const QString& message);

private:
    void cancelInternal(bool emitFinished);
    void waitForActiveTask();

    std::shared_ptr<engine::IPdfDocument> document_;
    QFuture<void> activeTask_;
    std::shared_ptr<std::atomic_bool> cancelFlag_;
    std::atomic<uint64_t> generation_{0};
    std::atomic_bool searching_{false};
};

} // namespace openpdf::ui
