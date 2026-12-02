#pragma once

#include "openpdf/core/Types.hpp"
#include "openpdf/domain/DocumentStructures.hpp"
#include "openpdf/engine/IPdfDocument.hpp"
#include "openpdf/rendering/PageLayoutEngine.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "reader/AsyncLifetime.hpp"
#include <QAbstractScrollArea>
#include <QColor>
#include <QTimer>
#include <QPainter>
#include <QImage>
#include <memory>
#include <string>
#include <cstdint>
#include <unordered_set>
#include <vector>

namespace openpdf::ui {

/// Viewport widget for a rendered PDF.
///
/// Responsibilities are intentionally narrow: page presentation, scroll and
/// zoom interaction, and forwarding render requests. Layout math lives in
/// PageLayoutEngine, rendering in RenderScheduler, and persistence in
/// ReaderSession. No widget is created per page.
class DocumentCanvas : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit DocumentCanvas(
        std::shared_ptr<rendering::RenderCache> cache,
        std::shared_ptr<rendering::RenderScheduler> scheduler,
        QWidget* parent = nullptr);
    ~DocumentCanvas() override;

    void setDocument(
        const std::string& documentId,
        std::shared_ptr<engine::IPdfDocument> document,
        std::vector<core::SizeF> pageSizes = {});
    void clearDocument();

    void setViewMode(core::ViewMode mode);
    void setZoomMode(core::ZoomMode mode);
    void setZoomFactor(double factor);
    void setRotation(core::Rotation rotation);
    void zoomIn();
    void zoomOut();
    void rotateClockwise();
    void setReadingBackground(core::ReadingBackground background);
    void goToPage(core::PageIndex pageIndex);

    void setSearchHighlights(core::PageIndex pageIndex, std::vector<core::RectF> boxes);
    void clearSearchHighlights();

    [[nodiscard]] core::PageIndex currentPage() const noexcept { return currentPage_; }
    [[nodiscard]] int pageCount() const noexcept { return pageCount_; }
    [[nodiscard]] bool isLayoutReady() const noexcept { return layoutReady_; }
    [[nodiscard]] double effectiveZoom() const noexcept { return layout_.effectiveZoom(); }
    [[nodiscard]] core::ViewMode viewMode() const noexcept { return config_.viewMode; }
    [[nodiscard]] core::ZoomMode zoomMode() const noexcept { return config_.zoomMode; }
    [[nodiscard]] core::Rotation rotation() const noexcept { return config_.rotation; }
    [[nodiscard]] core::ReadingBackground readingBackground() const noexcept { return readingBg_; }
    [[nodiscard]] int scrollOffsetY() const;
    [[nodiscard]] int scrollOffsetX() const;

    void restoreScrollOffset(double offsetY);
    void restoreScrollOffset(double offsetX, double offsetY);

signals:
    void currentPageChanged(int pageIndex);
    void zoomChanged(double effectiveZoom);
    void renderStatusChanged(const QString& status);
    /// Emitted for page, zoom, rotation, view-mode, and scroll changes so the
    /// owner can debounce persistence.
    void viewStateChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    void updateScrollBars();
    void requestVisiblePages();
    void loadPageGeometryAsync();
    void scheduleLayoutBuild();
    void buildLayoutAsync();
    void applyLayoutChange(bool preserveAnchor);
    void notifyViewStateChanged();
    [[nodiscard]] QColor readingBgColor() const noexcept;
    [[nodiscard]] core::RgbaColor readingBgRgba() const noexcept;
    [[nodiscard]] rendering::RenderCacheKey makeKey(core::PageIndex pageIndex) const;
    void drawSearchHighlights(
        QPainter& painter,
        core::PageIndex pageIndex,
        const core::RectF& pageRect,
        int scrollX,
        int scrollY) const;

    std::shared_ptr<rendering::RenderCache> cache_;
    std::shared_ptr<rendering::RenderScheduler> scheduler_;
    std::string documentId_;
    std::shared_ptr<engine::IPdfDocument> document_;

    rendering::PageLayoutEngine layout_;
    rendering::LayoutConfig config_;
    core::ReadingBackground readingBg_{core::ReadingBackground::Light};
    core::PageIndex currentPage_{0};
    int pageCount_{0};
    std::shared_ptr<const std::vector<core::SizeF>> pageSizes_;
    std::uint64_t documentGeneration_{0};
    std::uint64_t layoutGeneration_{0};
    bool layoutReady_{false};
    bool pendingScrollRestore_{false};
    QTimer layoutBuildDebounce_;
    double pendingScrollX_{0.0};
    double pendingScrollY_{0.0};

    std::vector<core::RectF> searchBoxes_;
    core::PageIndex searchPage_{-1};

    int lastScrollY_{0};
    int lastVisibleFront_{-1};
    int lastVisibleBack_{-1};
    AsyncLifetimePtr lifetime_;
};

} // namespace openpdf::ui
