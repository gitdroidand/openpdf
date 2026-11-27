#include "reader/DocumentCanvas.hpp"
#include <QKeyEvent>
#include <QPainter>
#include <QScrollBar>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace openpdf::ui {

DocumentCanvas::DocumentCanvas(
    std::shared_ptr<rendering::RenderCache> cache,
    std::shared_ptr<rendering::RenderScheduler> scheduler,
    QWidget* parent)
    : QAbstractScrollArea(parent)
    , cache_(std::move(cache))
    , scheduler_(std::move(scheduler)) {
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setAutoFillBackground(false);
}

void DocumentCanvas::setDocument(const std::string& documentId, std::shared_ptr<engine::IPdfDocument> document) {
    documentId_ = documentId;
    document_ = std::move(document);
    currentPage_ = 0;
    pageCount_ = document_ ? document_->pageCount() : 0;

    std::vector<core::SizeF> sizes;
    sizes.reserve(pageCount_);
    for (int i = 0; i < pageCount_; ++i) {
        auto p = document_->page(i);
        if (p.has_value()) {
            sizes.push_back((*p)->sizePoints());
        } else {
            sizes.push_back({612.0, 792.0});
        }
    }

    config_.dpi = logicalDpiX();
    layout_.setConfig(config_);
    layout_.setViewportSize({static_cast<double>(viewport()->width()), static_cast<double>(viewport()->height())});
    layout_.setPageSizes(std::move(sizes));
    updateScrollBars();
    requestVisiblePages();
    viewport()->update();
    emit currentPageChanged(currentPage_);
    emit zoomChanged(layout_.effectiveZoom());
}

void DocumentCanvas::clearDocument() {
    if (!documentId_.empty() && scheduler_) {
        scheduler_->cancelDocument(documentId_);
    }
    documentId_.clear();
    document_.reset();
    pageCount_ = 0;
    currentPage_ = 0;
    layout_.setPageSizes({});
    updateScrollBars();
    viewport()->update();
}

void DocumentCanvas::setViewMode(core::ViewMode mode) {
    config_.viewMode = mode;
    layout_.setConfig(config_);
    updateScrollBars();
    requestVisiblePages();
    viewport()->update();
}

void DocumentCanvas::setZoomMode(core::ZoomMode mode) {
    config_.zoomMode = mode;
    layout_.setConfig(config_);
    updateScrollBars();
    requestVisiblePages();
    viewport()->update();
    emit zoomChanged(layout_.effectiveZoom());
}

void DocumentCanvas::setZoomFactor(double factor) {
    config_.zoomMode = core::ZoomMode::Custom;
    config_.zoomFactor = std::clamp(factor, 0.1, 8.0);
    layout_.setConfig(config_);
    updateScrollBars();
    requestVisiblePages();
    viewport()->update();
    emit zoomChanged(layout_.effectiveZoom());
}

void DocumentCanvas::zoomIn() {
    setZoomFactor(layout_.effectiveZoom() * 1.15);
}

void DocumentCanvas::zoomOut() {
    setZoomFactor(layout_.effectiveZoom() / 1.15);
}

void DocumentCanvas::rotateClockwise() {
    const int deg = (static_cast<int>(config_.rotation) + 90) % 360;
    config_.rotation = static_cast<core::Rotation>(deg);
    layout_.setConfig(config_);
    updateScrollBars();
    requestVisiblePages();
    viewport()->update();
}

void DocumentCanvas::setReadingBackground(core::ReadingBackground bg) {
    readingBg_ = bg;
    requestVisiblePages();
    viewport()->update();
}

void DocumentCanvas::goToPage(core::PageIndex pageIndex) {
    if (pageCount_ <= 0) return;
    const int clamped = std::clamp(pageIndex, 0, pageCount_ - 1);
    currentPage_ = clamped;
    layout_.setCurrentPage(clamped);
    updateScrollBars();

    if (config_.viewMode == core::ViewMode::Continuous) {
        const auto rect = layout_.pageRect(clamped);
        verticalScrollBar()->setValue(static_cast<int>(rect.y - config_.verticalMargin));
    }
    requestVisiblePages();
    viewport()->update();
    emit currentPageChanged(currentPage_);
}

QColor DocumentCanvas::readingBgColor() const noexcept {
    switch (readingBg_) {
    case core::ReadingBackground::Sepia:
        return QColor("#F4ECD8");
    case core::ReadingBackground::Dark:
        return QColor("#181818");
    case core::ReadingBackground::Light:
    default:
        return QColor("#FFFFFF");
    }
}

void DocumentCanvas::updateScrollBars() {
    const auto total = layout_.totalContentSize();
    const int vpW = viewport()->width();
    const int vpH = viewport()->height();

    horizontalScrollBar()->setRange(0, std::max(0, static_cast<int>(std::ceil(total.width)) - vpW));
    horizontalScrollBar()->setPageStep(vpW);
    horizontalScrollBar()->setSingleStep(48);
    verticalScrollBar()->setRange(0, std::max(0, static_cast<int>(std::ceil(total.height)) - vpH));
    verticalScrollBar()->setPageStep(vpH);
    verticalScrollBar()->setSingleStep(48);
}

void DocumentCanvas::requestVisiblePages() {
    if (!document_ || !scheduler_) return;

    const core::RectF vpRect{
        static_cast<double>(horizontalScrollBar()->value()),
        static_cast<double>(verticalScrollBar()->value()),
        static_cast<double>(viewport()->width()),
        static_cast<double>(viewport()->height())
    };
    const auto visible = layout_.visiblePages(vpRect);
    const int scalePct = static_cast<int>(std::round(layout_.effectiveZoom() * 100.0));
    const double dpr = std::max(1.0, devicePixelRatioF());
    const int dprPct = static_cast<int>(std::round(dpr * 100.0));

    auto enqueuePage = [&](core::PageIndex idx, int priority) {
        if (idx < 0 || idx >= pageCount_) return;
        rendering::RenderCacheKey key{
            documentId_,
            idx,
            scalePct,
            dprPct,
            config_.rotation,
            readingBg_,
            false
        };
        if (cache_ && cache_->get(key).has_value()) {
            return;
        }
        rendering::RenderRequest req;
        req.key = key;
        req.document = document_;
        req.options.scale = layout_.effectiveZoom() * dpr;
        req.options.dpi = config_.dpi;
        req.options.rotation = config_.rotation;
        req.priority = priority;
        req.onComplete = [this](const rendering::RenderCacheKey&, core::Result<engine::RenderedBitmap>) {
            QMetaObject::invokeMethod(this, [this]() {
                viewport()->update();
            }, Qt::QueuedConnection);
        };
        scheduler_->enqueue(std::move(req));
    };

    for (const auto pageIdx : visible) {
        enqueuePage(pageIdx, 10);
    }
    if (!visible.empty()) {
        enqueuePage(visible.front() - 1, 1);
        enqueuePage(visible.back() + 1, 1);
    }
}

void DocumentCanvas::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(viewport());
    p.fillRect(viewport()->rect(), QColor("#18181B"));

    if (!document_) {
        p.setPen(QColor("#A0A09C"));
        p.drawText(viewport()->rect(), Qt::AlignCenter, "No document loaded");
        return;
    }

    const int scrollX = horizontalScrollBar()->value();
    const int scrollY = verticalScrollBar()->value();
    const core::RectF vpRect{
        static_cast<double>(scrollX),
        static_cast<double>(scrollY),
        static_cast<double>(viewport()->width()),
        static_cast<double>(viewport()->height())
    };

    const int scalePct = static_cast<int>(std::round(layout_.effectiveZoom() * 100.0));
    const double dpr = std::max(1.0, devicePixelRatioF());
    const int dprPct = static_cast<int>(std::round(dpr * 100.0));
    const auto visible = layout_.visiblePages(vpRect);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    for (const auto pageIdx : visible) {
        const auto r = layout_.pageRect(pageIdx);
        const QRectF target(r.x - scrollX, r.y - scrollY, r.width, r.height);

        p.fillRect(target, readingBgColor());
        p.setPen(QColor("#303030"));
        p.drawRect(target);

        rendering::RenderCacheKey key{
            documentId_,
            pageIdx,
            scalePct,
            dprPct,
            config_.rotation,
            readingBg_,
            false
        };
        if (cache_) {
            if (auto bmp = cache_->get(key); bmp.has_value() && bmp->isValid()) {
                const QImage::Format fmt = (bmp->format == engine::PixelFormat::BGRA8888)
                    ? QImage::Format_ARGB32
                    : QImage::Format_RGBA8888;
                QImage img(bmp->pixels.data(), bmp->width, bmp->height, bmp->strideBytes, fmt);
                img.setDevicePixelRatio(dpr);
                p.drawImage(target, img);
            }
        }
    }
}

void DocumentCanvas::resizeEvent(QResizeEvent* event) {
    QAbstractScrollArea::resizeEvent(event);
    layout_.setViewportSize({static_cast<double>(viewport()->width()), static_cast<double>(viewport()->height())});
    updateScrollBars();
    requestVisiblePages();
}

void DocumentCanvas::wheelEvent(QWheelEvent* event) {
    if (event->modifiers() & Qt::ControlModifier) {
        if (event->angleDelta().y() > 0) {
            zoomIn();
        } else if (event->angleDelta().y() < 0) {
            zoomOut();
        }
        event->accept();
        return;
    }

    const QPoint pixelDelta = event->pixelDelta();
    if (!pixelDelta.isNull()) {
        verticalScrollBar()->setValue(verticalScrollBar()->value() - pixelDelta.y());
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - pixelDelta.x());
    } else {
        const int dy = qRound(event->angleDelta().y() * 0.85);
        const int dx = qRound(event->angleDelta().x() * 0.85);
        if (event->modifiers() & Qt::ShiftModifier) {
            horizontalScrollBar()->setValue(horizontalScrollBar()->value() - dy);
        } else {
            verticalScrollBar()->setValue(verticalScrollBar()->value() - dy);
            horizontalScrollBar()->setValue(horizontalScrollBar()->value() - dx);
        }
    }
    event->accept();
}

void DocumentCanvas::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_PageDown) {
        goToPage(currentPage_ + 1);
        return;
    }
    if (event->key() == Qt::Key_PageUp) {
        goToPage(currentPage_ - 1);
        return;
    }
    if (event->key() == Qt::Key_Home) {
        goToPage(0);
        return;
    }
    if (event->key() == Qt::Key_End) {
        goToPage(pageCount_ - 1);
        return;
    }
    QAbstractScrollArea::keyPressEvent(event);
}

void DocumentCanvas::scrollContentsBy(int dx, int dy) {
    QAbstractScrollArea::scrollContentsBy(dx, dy);
    if (config_.viewMode == core::ViewMode::Continuous) {
        const auto page = layout_.primaryPageAt(static_cast<double>(verticalScrollBar()->value()));
        if (page != currentPage_) {
            currentPage_ = page;
            emit currentPageChanged(currentPage_);
        }
    }
    requestVisiblePages();
    viewport()->update();
}

} // namespace openpdf::ui
