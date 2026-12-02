#include "reader/SearchController.hpp"
#include <QMetaObject>
#include <QtConcurrent/QtConcurrentRun>
#include <utility>

namespace openpdf::ui {

SearchController::SearchController(QObject* parent)
    : QObject(parent) {}

SearchController::~SearchController() {
    cancelInternal(false);
    waitForActiveTask();
}

void SearchController::setDocument(std::shared_ptr<engine::IPdfDocument> document) {
    cancelInternal(false);
    waitForActiveTask();
    document_ = std::move(document);
}

void SearchController::clearDocument() {
    cancelInternal(false);
    waitForActiveTask();
    document_.reset();
}

void SearchController::start(const QString& query, bool caseSensitive, bool wholeWord) {
    cancelInternal(false);
    waitForActiveTask();

    if (!document_ || query.isEmpty()) {
        emit finished(0, false);
        return;
    }

    const uint64_t generation = generation_.fetch_add(1) + 1;
    auto cancelFlag = std::make_shared<std::atomic_bool>(false);
    cancelFlag_ = cancelFlag;
    searching_.store(true, std::memory_order_relaxed);

    auto document = document_;
    engine::SearchOptions options;
    options.query = query.toStdString();
    options.caseSensitive = caseSensitive;
    options.wholeWord = wholeWord;

    activeTask_ = QtConcurrent::run(
        [this, document = std::move(document), options = std::move(options), generation, cancelFlag]() {
            auto isCurrent = [&]() {
                return !cancelFlag->load(std::memory_order_relaxed) &&
                       generation_.load(std::memory_order_relaxed) == generation;
            };

            int total = 0;
            const int pageCount = document->pageCount();
            for (int page = 0; page < pageCount; ++page) {
                if (!isCurrent()) break;

                auto result = document->searchPage(page, options, cancelFlag.get());
                if (!result.has_value()) {
                    if (result.error().code != core::ErrorCode::Cancelled && isCurrent()) {
                        const QString message = QString::fromStdString(result.error().message);
                        QMetaObject::invokeMethod(this, [this, generation, message]() {
                            if (generation_.load(std::memory_order_relaxed) != generation) return;
                            searching_.store(false, std::memory_order_relaxed);
                            emit failed(message);
                        }, Qt::QueuedConnection);
                    }
                    break;
                }
                if (result->empty()) continue;

                total += static_cast<int>(result->size());
                auto batch = std::move(*result);
                QMetaObject::invokeMethod(this, [this, generation, batch = std::move(batch)]() {
                    if (generation_.load(std::memory_order_relaxed) != generation) return;
                    emit resultsBatch(batch);
                }, Qt::QueuedConnection);
            }

            const bool cancelled = !isCurrent();
            QMetaObject::invokeMethod(this, [this, generation, total, cancelled]() {
                if (generation_.load(std::memory_order_relaxed) != generation) return;
                searching_.store(false, std::memory_order_relaxed);
                emit finished(total, cancelled);
            }, Qt::QueuedConnection);
        });
}

void SearchController::cancel() {
    cancelInternal(true);
}

void SearchController::cancelInternal(bool emitFinished) {
    const bool wasSearching = searching_.exchange(false, std::memory_order_relaxed);
    if (cancelFlag_) {
        cancelFlag_->store(true, std::memory_order_relaxed);
    }
    generation_.fetch_add(1);
    if (emitFinished && wasSearching) {
        emit finished(0, true);
    }
}

void SearchController::waitForActiveTask() {
    if (activeTask_.isRunning()) {
        activeTask_.waitForFinished();
    }
    activeTask_ = {};
}

} // namespace openpdf::ui
