#pragma once

#include "openpdf/core/Types.hpp"
#include "openpdf/engine/IPdfDocument.hpp"
#include "openpdf/rendering/PageLayoutEngine.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include <QAbstractScrollArea>
#include <QImage>
#include <memory>
#include <string>
#include <unordered_map>

namespace openpdf::ui {

class DocumentCanvas : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit DocumentCanvas(
        std::shared_ptr<rendering::RenderCache> cache,
        std::shared_ptr<rendering::RenderScheduler> scheduler,
        QWidget* parent = nullptr);

    void setDocument(const std::string& documentId, std::shared_ptr<engine::IPdfDocument> document);
    void clearDocument();

    void setViewMode(core::ViewMode mode);
    void setZoomMode(core::ZoomMode mode);
    void setZoomFactor(double factor);
    void zoomIn();
    void zoomOut();
    void rotateClockwise();
    void setReadingBackground(core::ReadingBackground bg);
    void goToPage(core::PageIndex pageIndex);

    [[nodiscard]] core::PageIndex currentPage() const noexcept { return currentPage_; }
    [[nodiscard]] int pageCount() const noexcept { return pageCount_; }
    [[nodiscard]] double effectiveZoom() const noexcept { return layout_.effectiveZoom(); }
    [[nodiscard]] core::ViewMode viewMode() const noexcept { return config_.viewMode; }
    [[nodiscard]] core::ZoomMode zoomMode() const noexcept { return config_.zoomMode; }
    [[nodiscard]] core::Rotation rotation() const noexcept { return config_.rotation; }

signals:
    void currentPageChanged(int pageIndex);
    void zoomChanged(double effectiveZoom);
    void renderStatusChanged(const QString& status);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void scrollContentsBy(int dx, int dy) override;

private:
    void updateScrollBars();
    void requestVisiblePages();
    [[nodiscard]] QColor readingBgColor() const noexcept;

    std::shared_ptr<rendering::RenderCache> cache_;
    std::shared_ptr<rendering::RenderScheduler> scheduler_;
    std::string documentId_;
    std::shared_ptr<engine::IPdfDocument> document_;

    rendering::PageLayoutEngine layout_;
    rendering::LayoutConfig config_;
    core::ReadingBackground readingBg_{core::ReadingBackground::Light};
    core::PageIndex currentPage_{0};
    int pageCount_{0};
};

} // namespace openpdf::ui
