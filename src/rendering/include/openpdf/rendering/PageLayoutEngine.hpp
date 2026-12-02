#pragma once

#include "openpdf/core/Types.hpp"
#include <cstddef>
#include <vector>

namespace openpdf::rendering {

struct PageLayoutItem {
    core::PageIndex pageIndex{0};
    core::RectF rect;
};

struct LayoutConfig {
    core::ViewMode viewMode{core::ViewMode::Continuous};
    core::ZoomMode zoomMode{core::ZoomMode::FitWidth};
    double zoomFactor{1.0};
    core::Rotation rotation{core::Rotation::Deg0};
    double pageSpacing{16.0};
    double horizontalMargin{24.0};
    double verticalMargin{24.0};
    double dpi{96.0};

    bool operator==(const LayoutConfig& other) const noexcept = default;
};

/// A stable location inside the document used to preserve the visual
/// position across zoom, rotation, resize, and view-mode changes.
struct ScrollAnchor {
    core::PageIndex pageIndex{0};
    /// Fraction of the anchor page that sits above the viewport top.
    double fraction{0.0};
};

/// Computes page geometry independently of any widget or renderer.
///
/// Continuous mode lays out every page once (O(n) when the configuration
/// changes) and answers viewport queries with binary search over the page
/// bottom edges. Non-continuous modes only lay out the current spread, so
/// their query cost is constant. A page-index lookup table avoids any linear
/// scan of the document during painting or scrolling.
class PageLayoutEngine {
public:
    void setPageSizes(std::vector<core::SizeF> pageSizesPoints);
    void setViewportSize(core::SizeF viewportSizePx);
    void setConfig(const LayoutConfig& config);
    void setCurrentPage(core::PageIndex pageIndex);

    /// Applies page sizes, viewport, and configuration in one layout pass.
    /// Used when opening a document to avoid recalculating three times.
    void configure(
        const LayoutConfig& config,
        core::SizeF viewportSizePx,
        std::vector<core::SizeF> pageSizesPoints);

    [[nodiscard]] double effectiveZoom() const noexcept { return effectiveZoom_; }
    [[nodiscard]] core::SizeF totalContentSize() const noexcept { return totalContentSize_; }
    [[nodiscard]] const std::vector<PageLayoutItem>& items() const noexcept { return items_; }
    [[nodiscard]] bool isContinuous() const noexcept {
        return config_.viewMode == core::ViewMode::Continuous;
    }
    [[nodiscard]] int pageCount() const noexcept {
        return static_cast<int>(pageSizesPoints_.size());
    }
    [[nodiscard]] core::SizeF pageSizePoints(core::PageIndex pageIndex) const;

    [[nodiscard]] std::vector<core::PageIndex> visiblePages(const core::RectF& viewportRect) const;
    [[nodiscard]] core::PageIndex primaryPageAt(double scrollY) const;
    [[nodiscard]] core::RectF pageRect(core::PageIndex pageIndex) const;

    [[nodiscard]] ScrollAnchor anchorAt(double scrollY) const;
    [[nodiscard]] double scrollForAnchor(const ScrollAnchor& anchor) const;

    void recalculate();

private:
    [[nodiscard]] core::SizeF rotatedSizePoints(core::SizeF pt, core::Rotation rot) const noexcept;
    [[nodiscard]] double computeEffectiveZoom() const noexcept;
    [[nodiscard]] std::size_t firstItemEndingAtOrAfter(double y) const noexcept;

    std::vector<core::SizeF> pageSizesPoints_;
    core::SizeF viewportSizePx_{800.0, 600.0};
    LayoutConfig config_;
    core::PageIndex currentPage_{0};

    double effectiveZoom_{1.0};
    core::SizeF totalContentSize_{0.0, 0.0};
    std::vector<PageLayoutItem> items_;
    /// Bottom edge of each item, ascending. Enables O(log n) viewport queries.
    std::vector<double> itemBottoms_;
    /// Page index to item index for continuous mode (-1 when not laid out).
    std::vector<int> pageToItem_;
};

} // namespace openpdf::rendering
