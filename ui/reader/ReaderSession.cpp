#include "reader/ReaderSession.hpp"
#include <QTimer>
#include <algorithm>
#include <utility>

namespace openpdf::ui {

namespace {
constexpr int kDefaultDebounceMs = 600;
}

ReaderSession::ReaderSession(
    std::shared_ptr<application::DocumentService> documentService,
    QObject* parent)
    : QObject(parent)
    , documentService_(std::move(documentService))
    , timer_(new QTimer(this)) {
    timer_->setSingleShot(true);
    timer_->setInterval(kDefaultDebounceMs);
    connect(timer_, &QTimer::timeout, this, &ReaderSession::commit);
}

ReaderSession::~ReaderSession() {
    flush();
}

void ReaderSession::begin(const std::string& documentId) {
    flush();
    documentId_ = documentId;
}

void ReaderSession::end() {
    flush();
    documentId_.clear();
    pending_.reset();
    timer_->stop();
}

void ReaderSession::schedule(const domain::ReadingPosition& position) {
    if (documentId_.empty() || position.documentId != documentId_) {
        return;
    }
    pending_ = position;
    timer_->start(); // restarts the debounce window
}

void ReaderSession::saveNow(const domain::ReadingPosition& position) {
    if (documentId_.empty() || position.documentId != documentId_) {
        return;
    }
    pending_ = position;
    flush();
}

void ReaderSession::flush() {
    timer_->stop();
    commit();
}

void ReaderSession::setDebounceInterval(int milliseconds) {
    timer_->setInterval(std::max(0, milliseconds));
}

int ReaderSession::debounceInterval() const noexcept {
    return timer_->interval();
}

void ReaderSession::commit() {
    if (!pending_.has_value()) {
        return;
    }
    auto position = std::move(*pending_);
    pending_.reset();
    if (!documentService_) {
        return;
    }
    auto result = documentService_->saveReadingPosition(position);
    if (!result.has_value()) {
        emit saveFailed(QString::fromStdString(result.error().message));
    }
}

} // namespace openpdf::ui
