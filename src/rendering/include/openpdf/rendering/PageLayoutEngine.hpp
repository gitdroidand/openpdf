#pragma once

#include "openpdf/core/Types.hpp"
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
};

class PageLayoutEngine {
public:
    void setPageSizes(std::vector<core::SizeF> pageSizesPoints);
    void setViewportSize(core::SizeF viewportSizePx);
    void setConfig(const LayoutConfig& config);
    void setCurrentPage(core::PageIndex pageIndex);

    [[nodiscard]] double effectiveZoom() const noexcept { return effectiveZoom_; }
    [[nodiscard]] core::SizeF totalContentSize() const noexcept { return totalContentSize_; }
    [[nodiscard]] const std::vector<PageLayoutItem>& items() const noexcept { return items_; }

    [[nodiscard]] std::vector<core::PageIndex> visiblePages(const core::RectF& viewportRect) const;
    [[nodiscard]] core::PageIndex primaryPageAt(double scrollY) const;
    [[nodiscard]] core::RectF pageRect(core::PageIndex pageIndex) const;

    void recalculate();

private:
    [[nodiscard]] core::SizeF rotatedSizePoints(core::SizeF pt, core::Rotation rot) const noexcept;
    [[nodiscard]] double computeEffectiveZoom() const noexcept;

    std::vector<core::SizeF> pageSizesPoints_;
    core::SizeF viewportSizePx_{800.0, 600.0};
    LayoutConfig config_;
    core::PageIndex currentPage_{0};

    double effectiveZoom_{1.0};
    core::SizeF totalContentSize_{0.0, 0.0};
    std::vector<PageLayoutItem> items_;
};

} // namespace openpdf::rendering
