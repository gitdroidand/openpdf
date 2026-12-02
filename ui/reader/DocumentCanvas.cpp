#include "reader/DocumentCanvas.hpp"
#include <QKeyEvent>
#include <QPainter>
#include <QScrollBar>
#include <QWheelEvent>
#include <QMetaObject>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <cmath>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace openpdf::ui {

namespace {

core::RgbaColor toRgba(const QColor& color) {
    return {
        static_cast<uint8_t>(color.red()),
        static_cast<uint8_t>(color.green()),
        static_cast<uint8_t>(color.blue()),
        255
    };
}

int roundedScrollBarValue(QScrollBar* bar, double value) {
    return std::clamp(
        static_cast<int>(std::llround(value)),
        bar->minimum(),
        bar->maximum());
}

} // namespace

DocumentCanvas::DocumentCanvas(
    std::shared_ptr<rendering::RenderCache> cache,
    std::shared_ptr<rendering::RenderScheduler> scheduler,
    QWidget* parent)
    : QAbstractScrollArea(parent)
    , cache_(std::move(cache))
    , scheduler_(std::move(scheduler))
    , lifetime_(std::make_shared<AsyncLifetime>()) {
    layoutBuildDebounce_.setSingleShot(true);
    connect(&layoutBuildDebounce_, &QTimer::timeout,
            this, &DocumentCanvas::buildLayoutAsync);
    setFocusPolicy(Qt::StrongFocus);
    viewport()->setAutoFillBackground(false);
    config_.dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
}

DocumentCanvas::~DocumentCanvas() {
    {
        std::lock_guard lock(lifetime_->mutex);
        lifetime_->alive = false;
    }
    if (!documentId_.empty() && scheduler_) {
        scheduler_->cancelDocument(documentId_);
    }
}

void DocumentCanvas::setDocument(
    const std::string& documentId,
    std::shared_ptr<engine::IPdfDocument> document,
    std::vector<core::SizeF> sizes) {
    if (!documentId_.empty() && scheduler_) {
        scheduler_->cancelDocument(documentId_);
    }

    layoutBuildDebounce_.stop();
    ++documentGeneration_;
    ++layoutGeneration_;
    documentId_ = documentId;
    document_ = std::move(document);
    currentPage_ = 0;
    pageCount_ = document_ ? std::max(0, document_->pageCount()) : 0;
    config_.dpi = logicalDpiX() > 0 ? logicalDpiX() : 96.0;
    pageSizes_.reset();
    layoutReady_ = false;
    pendingScrollRestore_ = false;
    layout_.setPageSizes({});

    if (document_ && pageCount_ > 0) {
        if (static_cast<int>(sizes.size()) == pageCount_) {
            pageSizes_ = std::make_shared<const std::vector<core::SizeF>>(std::move(sizes));
            scheduleLayoutBuild();
        } else {
            loadPageGeometryAsync();
        }
    } else if (document_) {
        layout_.configure(config_,
            {static_cast<double>(viewport()->width()), static_cast<double>(viewport()->height())}, {});
        layoutReady_ = true;
    }
    updateScrollBars();
    horizontalScrollBar()->setValue(0);
    verticalScrollBar()->setValue(0);
    lastScrollY_ = 0;
    lastVisibleFront_ = -1;
    lastVisibleBack_ = -1;
    clearSearchHighlights();
    requestVisiblePages();
    viewport()->update();

    emit currentPageChanged(currentPage_);
    emit zoomChanged(layout_.effectiveZoom());
}

void DocumentCanvas::loadPageGeometryAsync() {
    if (!document_ || pageCount_ <= 0) return;
    const auto document = document_;
    const auto lifetime = lifetime_;
    const auto generation = documentGeneration_;
    const int expectedCount = pageCount_;

    QtConcurrent::run([this, document, lifetime, generation, expectedCount]() {
        std::vector<core::SizeF> sizes;
        auto result = document->pageSizes();
        if (result.has_value() && static_cast<int>(result->size()) == expectedCount) {
            sizes = std::move(*result);
        } else {
            sizes.assign(static_cast<std::size_t>(expectedCount), core::SizeF{612.0, 792.0});
        }
        auto sharedSizes = std::make_shared<const std::vector<core::SizeF>>(std::move(sizes));
        postIfAlive(lifetime, this, [this, generation, sharedSizes]() {
            if (generation != documentGeneration_ || !document_) return;
            pageSizes_ = sharedSizes;
            scheduleLayoutBuild();
        });
    });
}

void DocumentCanvas::scheduleLayoutBuild() {
    if (!pageSizes_ || !document_) return;
    ++layoutGeneration_;
    layoutBuildDebounce_.start(40);
}

void DocumentCanvas::buildLayoutAsync() {
    if (!pageSizes_ || !document_) return;
    const auto sizes = pageSizes_;
    const auto lifetime = lifetime_;
    const auto documentGeneration = documentGeneration_;
    const auto layoutGeneration = layoutGeneration_;
    const auto config = config_;
    const core::SizeF viewportSize{
        static_cast<double>(viewport()->width()),
        static_cast<double>(viewport()->height())};
    const auto currentPage = currentPage_;

    QtConcurrent::run([this, sizes, lifetime, documentGeneration, layoutGeneration,
                       config, viewportSize, currentPage]() {
        auto builtLayout = std::make_shared<rendering::PageLayoutEngine>();
        builtLayout->configure(config, viewportSize, *sizes);
        builtLayout->setCurrentPage(currentPage);
        postIfAlive(lifetime, this,
            [this, documentGeneration, layoutGeneration, builtLayout]() {
                if (documentGeneration != documentGeneration_ ||
                    layoutGeneration != layoutGeneration_ || !document_) return;

                const bool hadLayout = layoutReady_;
                const auto anchor = hadLayout
                    ? layout_.anchorAt(static_cast<double>(verticalScrollBar()->value()))
                    : rendering::ScrollAnchor{currentPage_, 0.0};
                layout_ = std::move(*builtLayout);
                layoutReady_ = true;
                updateScrollBars();

                if (pendingScrollRestore_) {
                    horizontalScrollBar()->setValue(roundedScrollBarValue(
                        horizontalScrollBar(), pendingScrollX_));
                    verticalScrollBar()->setValue(roundedScrollBarValue(
                        verticalScrollBar(), pendingScrollY_));
                    pendingScrollRestore_ = false;
                } else if (hadLayout) {
                    verticalScrollBar()->setValue(roundedScrollBarValue(
                        verticalScrollBar(), layout_.scrollForAnchor(anchor)));
                } else {
                    goToPage(currentPage_);
                }

                requestVisiblePages();
                viewport()->update();
                emit zoomChanged(layout_.effectiveZoom());
            });
    });
}

void DocumentCanvas::clearDocument() {
    if (!documentId_.empty() && scheduler_) {
        scheduler_->cancelDocument(documentId_);
    }
    layoutBuildDebounce_.stop();
    ++documentGeneration_;
    ++layoutGeneration_;
    documentId_.clear();
    document_.reset();
    pageSizes_.reset();
    layoutReady_ = false;
    pendingScrollRestore_ = false;
    pageCount_ = 0;
    currentPage_ = 0;
    searchPage_ = -1;
    searchBoxes_.clear();
    layout_.setPageSizes({});
    updateScrollBars();
    viewport()->update();
    emit currentPageChanged(0);
}

void DocumentCanvas::setViewMode(core::ViewMode mode) {
    config_.viewMode = mode;
    if (layoutReady_) layout_.setCurrentPage(currentPage_);
    applyLayoutChange(true);
    emit zoomChanged(layout_.effectiveZoom());
}

void DocumentCanvas::setZoomMode(core::ZoomMode mode) {
    config_.zoomMode = mode;
    applyLayoutChange(true);
    emit zoomChanged(layout_.effectiveZoom());
}

void DocumentCanvas::setZoomFactor(double factor) {
    config_.zoomMode = core::ZoomMode::Custom;
    config_.zoomFactor = std::clamp(factor, 0.1, 8.0);
    applyLayoutChange(true);
    emit zoomChanged(layout_.effectiveZoom());
}

void DocumentCanvas::setRotation(core::Rotation rotation) {
    config_.rotation = rotation;
    if (layoutReady_) layout_.setCurrentPage(currentPage_);
    applyLayoutChange(true);
    emit zoomChanged(layout_.effectiveZoom());
}

void DocumentCanvas::zoomIn() {
    setZoomFactor(layout_.effectiveZoom() * 1.15);
}

void DocumentCanvas::zoomOut() {
    setZoomFactor(layout_.effectiveZoom() / 1.15);
}

void DocumentCanvas::rotateClockwise() {
    const int degrees = (static_cast<int>(config_.rotation) + 90) % 360;
    setRotation(static_cast<core::Rotation>(degrees));
}

void DocumentCanvas::setReadingBackground(core::ReadingBackground background) {
    readingBg_ = background;
    requestVisiblePages();
    viewport()->update();
    notifyViewStateChanged();
}

void DocumentCanvas::goToPage(core::PageIndex pageIndex) {
    if (pageCount_ <= 0) return;
    const int clamped = std::clamp(pageIndex, 0, pageCount_ - 1);
    currentPage_ = clamped;
    if (!layoutReady_) {
        emit currentPageChanged(currentPage_);
        notifyViewStateChanged();
        return;
    }
    layout_.setCurrentPage(clamped);
    updateScrollBars();

    if (config_.viewMode == core::ViewMode::Continuous) {
        const auto rect = layout_.pageRect(clamped);
        verticalScrollBar()->setValue(roundedScrollBarValue(
            verticalScrollBar(), rect.y - config_.verticalMargin));
    } else {
        verticalScrollBar()->setValue(0);
        horizontalScrollBar()->setValue(0);
    }

    requestVisiblePages();
    viewport()->update();
    emit currentPageChanged(currentPage_);
    notifyViewStateChanged();
}

void DocumentCanvas::setSearchHighlights(
    core::PageIndex pageIndex,
    std::vector<core::RectF> boxes) {
    searchPage_ = pageIndex;
    searchBoxes_ = std::move(boxes);
    viewport()->update();
}

void DocumentCanvas::clearSearchHighlights() {
    if (searchPage_ == -1 && searchBoxes_.empty()) return;
    searchPage_ = -1;
    searchBoxes_.clear();
    viewport()->update();
}

int DocumentCanvas::scrollOffsetY() const {
    return verticalScrollBar()->value();
}

int DocumentCanvas::scrollOffsetX() const {
    return horizontalScrollBar()->value();
}

void DocumentCanvas::restoreScrollOffset(double offsetY) {
    restoreScrollOffset(horizontalScrollBar()->value(), offsetY);
}

void DocumentCanvas::restoreScrollOffset(double offsetX, double offsetY) {
    if (!layoutReady_) {
        pendingScrollRestore_ = true;
        pendingScrollX_ = offsetX;
        pendingScrollY_ = offsetY;
        return;
    }
    horizontalScrollBar()->setValue(roundedScrollBarValue(horizontalScrollBar(), offsetX));
    verticalScrollBar()->setValue(roundedScrollBarValue(verticalScrollBar(), offsetY));
}

void DocumentCanvas::updateScrollBars() {
    const auto total = layout_.totalContentSize();
    const int viewportWidth = viewport()->width();
    const int viewportHeight = viewport()->height();

    horizontalScrollBar()->setRange(
        0, std::max(0, static_cast<int>(std::ceil(total.width)) - viewportWidth));
    horizontalScrollBar()->setPageStep(viewportWidth);
    horizontalScrollBar()->setSingleStep(48);
    verticalScrollBar()->setRange(
        0, std::max(0, static_cast<int>(std::ceil(total.height)) - viewportHeight));
    verticalScrollBar()->setPageStep(viewportHeight);
    verticalScrollBar()->setSingleStep(48);
}

void DocumentCanvas::applyLayoutChange(bool preserveAnchor) {
    if (document_ && pageSizes_) {
        scheduleLayoutBuild();
        viewport()->update();
        notifyViewStateChanged();
        return;
    }
    if (document_ && !layoutReady_) {
        viewport()->update();
        notifyViewStateChanged();
        return;
    }
    const rendering::ScrollAnchor anchor =
        layout_.anchorAt(static_cast<double>(verticalScrollBar()->value()));

    layout_.setConfig(config_);
    updateScrollBars();

    if (preserveAnchor && !layout_.items().empty()) {
        verticalScrollBar()->setValue(roundedScrollBarValue(
            verticalScrollBar(), layout_.scrollForAnchor(anchor)));
    }

    requestVisiblePages();
    viewport()->update();
    notifyViewStateChanged();
}

void DocumentCanvas::notifyViewStateChanged() {
    emit viewStateChanged();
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

core::RgbaColor DocumentCanvas::readingBgRgba() const noexcept {
    return toRgba(readingBgColor());
}

rendering::RenderCacheKey DocumentCanvas::makeKey(core::PageIndex pageIndex) const {
    return rendering::RenderCacheKey{
        documentId_,
        pageIndex,
        static_cast<int>(std::round(layout_.effectiveZoom() * 100.0)),
        static_cast<int>(std::round(std::max(1.0, devicePixelRatioF()) * 100.0)),
        config_.rotation,
        readingBg_,
        false
    };
}

void DocumentCanvas::requestVisiblePages() {
    if (!document_ || !scheduler_ || pageCount_ <= 0 || !layoutReady_) {
        return;
    }

    const core::RectF viewportRect{
        static_cast<double>(horizontalScrollBar()->value()),
        static_cast<double>(verticalScrollBar()->value()),
        static_cast<double>(viewport()->width()),
        static_cast<double>(viewport()->height())
    };
    const auto visible = layout_.visiblePages(viewportRect);

    const int scrollY = verticalScrollBar()->value();
    const bool scrollingDown = scrollY >= lastScrollY_;
    lastScrollY_ = scrollY;

    const int firstVisible = visible.empty() ? currentPage_ : visible.front();
    const int lastVisible = visible.empty() ? currentPage_ : visible.back();
    const bool movedForward = firstVisible > lastVisibleFront_;
    const bool movedBackward = firstVisible < lastVisibleFront_ && lastVisibleFront_ >= 0;
    const bool forward = movedForward || (!movedBackward && scrollingDown);
    lastVisibleFront_ = firstVisible;
    lastVisibleBack_ = lastVisible;

    struct Candidate {
        core::PageIndex page;
        int priority;
    };
    std::vector<Candidate> candidates;
    candidates.reserve(visible.size() + 4);

    for (const auto page : visible) {
        candidates.push_back({page, 100});
    }
    if (!visible.empty()) {
        candidates.push_back({visible.front() - 1, 30});
        candidates.push_back({visible.back() + 1, 30});
        if (forward) {
            candidates.push_back({visible.back() + 2, 10});
            candidates.push_back({visible.front() - 2, 5});
        } else {
            candidates.push_back({visible.front() - 2, 10});
            candidates.push_back({visible.back() + 2, 5});
        }
    }

    std::unordered_set<core::PageIndex> seen;
    std::unordered_set<rendering::RenderCacheKey, rendering::RenderCacheKeyHash> keep;
    const double dpr = std::max(1.0, devicePixelRatioF());
    const core::RgbaColor background = readingBgRgba();

    for (const auto& candidate : candidates) {
        if (candidate.page < 0 || candidate.page >= pageCount_) continue;
        if (!seen.insert(candidate.page).second) continue;

        const auto key = makeKey(candidate.page);
        keep.insert(key);
        if (cache_ && cache_->getShared(key)) {
            continue;
        }

        rendering::RenderRequest request;
        request.key = key;
        request.document = document_;
        request.options.scale = layout_.effectiveZoom() * dpr;
        request.options.dpi = config_.dpi;
        request.options.rotation = config_.rotation;
        request.options.backgroundColor = background;
        request.priority = candidate.priority;
        request.onComplete = [lifetime = lifetime_, this](
                                 const rendering::RenderCacheKey&,
                                 core::Result<engine::RenderedBitmap>) {
            postIfAlive(lifetime, this, [this]() { viewport()->update(); });
        };
        scheduler_->enqueue(std::move(request));
    }

    // Drop requests for pages that scrolled away. Thumbnail renders owned by
    // the page navigator are preserved.
    scheduler_->cancelDocumentExcept(documentId_, keep, true);
}

void DocumentCanvas::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter(viewport());
    painter.fillRect(viewport()->rect(), QColor("#18181B"));

    if (!document_) {
        painter.setPen(QColor("#A0A09C"));
        painter.drawText(viewport()->rect(), Qt::AlignCenter, QStringLiteral("No document loaded"));
        return;
    }

    if (!layoutReady_) {
        painter.setPen(QColor("#A0A09C"));
        painter.drawText(viewport()->rect(), Qt::AlignCenter,
            QStringLiteral("Preparing page layout…"));
        return;
    }

    const int scrollX = horizontalScrollBar()->value();
    const int scrollY = verticalScrollBar()->value();
    const core::RectF viewportRect{
        static_cast<double>(scrollX),
        static_cast<double>(scrollY),
        static_cast<double>(viewport()->width()),
        static_cast<double>(viewport()->height())
    };

    const double dpr = std::max(1.0, devicePixelRatioF());
    const auto visible = layout_.visiblePages(viewportRect);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    for (const auto pageIndex : visible) {
        const auto rect = layout_.pageRect(pageIndex);
        const QRectF target(
            rect.x - scrollX, rect.y - scrollY, rect.width, rect.height);

        painter.fillRect(target, readingBgColor());
        painter.setPen(QColor("#303030"));
        painter.drawRect(target);

        const auto key = makeKey(pageIndex);
        if (cache_) {
            if (auto bitmap = cache_->getShared(key); bitmap && bitmap->isValid()) {
                const QImage::Format format = (bitmap->format == engine::PixelFormat::BGRA8888)
                    ? QImage::Format_ARGB32
                    : QImage::Format_RGBA8888;
                QImage image(
                    bitmap->pixels.data(),
                    bitmap->width,
                    bitmap->height,
                    bitmap->strideBytes,
                    format);
                image.setDevicePixelRatio(dpr);
                painter.drawImage(target, image);
            }
        }

        drawSearchHighlights(painter, pageIndex, rect, scrollX, scrollY);
    }
}

void DocumentCanvas::drawSearchHighlights(
    QPainter& painter,
    core::PageIndex pageIndex,
    const core::RectF& pageRect,
    int scrollX,
    int scrollY) const {
    if (searchPage_ != pageIndex || searchBoxes_.empty()) return;
    const auto pageSize = layout_.pageSizePoints(pageIndex);
    if (pageSize.width <= 0.0 || pageSize.height <= 0.0) return;

    const int rotation = static_cast<int>(config_.rotation);
    const double width = pageSize.width;
    const double height = pageSize.height;
    const bool swapped = rotation == 90 || rotation == 270;
    const double rotatedWidth = swapped ? height : width;
    const double rotatedHeight = swapped ? width : height;
    if (rotatedWidth <= 0.0 || rotatedHeight <= 0.0) return;

    auto mapPoint = [&](double x, double y) -> QPointF {
        double rx = x;
        double ry = y;
        switch (rotation) {
        case 90:
            rx = height - y;
            ry = x;
            break;
        case 180:
            rx = width - x;
            ry = height - y;
            break;
        case 270:
            rx = y;
            ry = width - x;
            break;
        default:
            break;
        }
        return {
            pageRect.x + (rx / rotatedWidth) * pageRect.width - scrollX,
            pageRect.y + (ry / rotatedHeight) * pageRect.height - scrollY
        };
    };

    painter.save();
    painter.setPen(QPen(QColor(214, 140, 0), 1.0));
    painter.setBrush(QColor(255, 214, 0, 90));
    for (const auto& box : searchBoxes_) {
        const QPointF first = mapPoint(box.x, box.y);
        const QPointF second = mapPoint(box.x + box.width, box.y + box.height);
        const QRectF highlight = QRectF(first, second).normalized();
        painter.drawRect(highlight);
    }
    painter.restore();
}

void DocumentCanvas::resizeEvent(QResizeEvent* event) {
    QAbstractScrollArea::resizeEvent(event);
    if (document_ && pageSizes_) {
        scheduleLayoutBuild();
        return;
    }
    if (document_ && !layoutReady_) return;

    const rendering::ScrollAnchor anchor =
        layout_.anchorAt(static_cast<double>(verticalScrollBar()->value()));
    layout_.setViewportSize(
        {static_cast<double>(viewport()->width()), static_cast<double>(viewport()->height())});
    updateScrollBars();
    if (!layout_.items().empty()) {
        verticalScrollBar()->setValue(roundedScrollBarValue(
            verticalScrollBar(), layout_.scrollForAnchor(anchor)));
    }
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
    if (config_.viewMode == core::ViewMode::Continuous && !layout_.items().empty()) {
        const auto page = layout_.primaryPageAt(
            static_cast<double>(verticalScrollBar()->value()));
        if (page != currentPage_) {
            currentPage_ = page;
            layout_.setCurrentPage(page);
            emit currentPageChanged(currentPage_);
        }
    }
    requestVisiblePages();
    viewport()->update();
    notifyViewStateChanged();
}

} // namespace openpdf::ui
