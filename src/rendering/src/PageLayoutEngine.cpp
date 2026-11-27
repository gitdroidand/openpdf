#include "openpdf/rendering/PageLayoutEngine.hpp"
#include <algorithm>
#include <cmath>

namespace openpdf::rendering {

void PageLayoutEngine::setPageSizes(std::vector<core::SizeF> pageSizesPoints) {
    pageSizesPoints_ = std::move(pageSizesPoints);
    recalculate();
}

void PageLayoutEngine::setViewportSize(core::SizeF viewportSizePx) {
    viewportSizePx_ = viewportSizePx;
    recalculate();
}

void PageLayoutEngine::setConfig(const LayoutConfig& config) {
    config_ = config;
    recalculate();
}

void PageLayoutEngine::setCurrentPage(core::PageIndex pageIndex) {
    currentPage_ = std::clamp(pageIndex, 0, std::max(0, static_cast<int>(pageSizesPoints_.size()) - 1));
    if (config_.viewMode != core::ViewMode::Continuous) {
        recalculate();
    }
}

core::SizeF PageLayoutEngine::rotatedSizePoints(core::SizeF pt, core::Rotation rot) const noexcept {
    if (rot == core::Rotation::Deg90 || rot == core::Rotation::Deg270) {
        return {pt.height, pt.width};
    }
    return pt;
}

double PageLayoutEngine::computeEffectiveZoom() const noexcept {
    if (pageSizesPoints_.empty()) {
        return config_.zoomFactor;
    }

    if (config_.zoomMode == core::ZoomMode::Custom) {
        return std::clamp(config_.zoomFactor, 0.1, 8.0);
    }

    const double ptToPx = config_.dpi / 72.0;
    const double availW = std::max(100.0, viewportSizePx_.width - 2.0 * config_.horizontalMargin);
    const double availH = std::max(100.0, viewportSizePx_.height - 2.0 * config_.verticalMargin);

    double refW = 0.0;
    double refH = 0.0;
    if (config_.viewMode == core::ViewMode::Continuous) {
        for (const auto& sz : pageSizesPoints_) {
            auto r = rotatedSizePoints(sz, config_.rotation);
            refW = std::max(refW, r.width);
            refH = std::max(refH, r.height);
        }
    } else {
        const int idx = std::clamp(currentPage_, 0, static_cast<int>(pageSizesPoints_.size()) - 1);
        auto r = rotatedSizePoints(pageSizesPoints_[idx], config_.rotation);
        refW = r.width;
        refH = r.height;
        if (config_.viewMode == core::ViewMode::TwoPage && idx + 1 < static_cast<int>(pageSizesPoints_.size())) {
            auto r2 = rotatedSizePoints(pageSizesPoints_[idx + 1], config_.rotation);
            refW += r2.width + config_.pageSpacing / ptToPx;
            refH = std::max(refH, r2.height);
        }
    }

    if (refW <= 0.0 || refH <= 0.0) {
        return 1.0;
    }

    const double zoomW = availW / (refW * ptToPx);
    const double zoomH = availH / (refH * ptToPx);

    if (config_.zoomMode == core::ZoomMode::FitWidth) {
        return std::clamp(zoomW, 0.1, 8.0);
    }
    return std::clamp(std::min(zoomW, zoomH), 0.1, 8.0);
}

void PageLayoutEngine::recalculate() {
    items_.clear();
    if (pageSizesPoints_.empty()) {
        totalContentSize_ = {0.0, 0.0};
        effectiveZoom_ = config_.zoomFactor;
        return;
    }

    effectiveZoom_ = computeEffectiveZoom();
    const double scale = (config_.dpi / 72.0) * effectiveZoom_;

    if (config_.viewMode == core::ViewMode::SinglePage) {
        const int idx = std::clamp(currentPage_, 0, static_cast<int>(pageSizesPoints_.size()) - 1);
        const auto r = rotatedSizePoints(pageSizesPoints_[idx], config_.rotation);
        const double w = r.width * scale;
        const double h = r.height * scale;
        const double contentW = std::max(viewportSizePx_.width, w + 2.0 * config_.horizontalMargin);
        const double contentH = std::max(viewportSizePx_.height, h + 2.0 * config_.verticalMargin);
        const double x = (contentW - w) * 0.5;
        const double y = (contentH - h) * 0.5;
        items_.push_back({idx, {x, y, w, h}});
        totalContentSize_ = {contentW, contentH};
        return;
    }

    if (config_.viewMode == core::ViewMode::TwoPage) {
        const int idx = std::clamp(currentPage_, 0, static_cast<int>(pageSizesPoints_.size()) - 1);
        const int leftIdx = (idx % 2 == 0) ? idx : idx - 1;
        const int rightIdx = leftIdx + 1;

        const auto r1 = rotatedSizePoints(pageSizesPoints_[leftIdx], config_.rotation);
        const double w1 = r1.width * scale;
        const double h1 = r1.height * scale;

        double totalW = w1;
        double maxH = h1;
        double w2 = 0.0;
        double h2 = 0.0;
        const bool hasRight = rightIdx < static_cast<int>(pageSizesPoints_.size());
        if (hasRight) {
            const auto r2 = rotatedSizePoints(pageSizesPoints_[rightIdx], config_.rotation);
            w2 = r2.width * scale;
            h2 = r2.height * scale;
            totalW += config_.pageSpacing + w2;
            maxH = std::max(maxH, h2);
        }

        const double contentW = std::max(viewportSizePx_.width, totalW + 2.0 * config_.horizontalMargin);
        const double contentH = std::max(viewportSizePx_.height, maxH + 2.0 * config_.verticalMargin);
        const double startX = (contentW - totalW) * 0.5;
        const double startY = (contentH - maxH) * 0.5;

        items_.push_back({leftIdx, {startX, startY + (maxH - h1) * 0.5, w1, h1}});
        if (hasRight) {
            items_.push_back({rightIdx, {startX + w1 + config_.pageSpacing, startY + (maxH - h2) * 0.5, w2, h2}});
        }
        totalContentSize_ = {contentW, contentH};
        return;
    }

    // Continuous mode
    double maxPageW = 0.0;
    for (const auto& sz : pageSizesPoints_) {
        const auto r = rotatedSizePoints(sz, config_.rotation);
        maxPageW = std::max(maxPageW, r.width * scale);
    }

    const double contentW = std::max(viewportSizePx_.width, maxPageW + 2.0 * config_.horizontalMargin);
    double y = config_.verticalMargin;
    items_.reserve(pageSizesPoints_.size());

    for (int i = 0; i < static_cast<int>(pageSizesPoints_.size()); ++i) {
        const auto r = rotatedSizePoints(pageSizesPoints_[i], config_.rotation);
        const double w = r.width * scale;
        const double h = r.height * scale;
        const double x = (contentW - w) * 0.5;
        items_.push_back({i, {x, y, w, h}});
        y += h + config_.pageSpacing;
    }

    const double contentH = std::max(viewportSizePx_.height, y - config_.pageSpacing + config_.verticalMargin);
    totalContentSize_ = {contentW, contentH};
}

std::vector<core::PageIndex> PageLayoutEngine::visiblePages(const core::RectF& viewportRect) const {
    std::vector<core::PageIndex> result;
    const double vpTop = viewportRect.y;
    const double vpBottom = viewportRect.y + viewportRect.height;

    for (const auto& item : items_) {
        const double itemTop = item.rect.y;
        const double itemBottom = item.rect.y + item.rect.height;
        if (itemBottom >= vpTop && itemTop <= vpBottom) {
            result.push_back(item.pageIndex);
        }
    }
    return result;
}

core::PageIndex PageLayoutEngine::primaryPageAt(double scrollY) const {
    if (items_.empty()) return 0;
    for (const auto& item : items_) {
        if (item.rect.y + item.rect.height >= scrollY + 20.0) {
            return item.pageIndex;
        }
    }
    return items_.back().pageIndex;
}

core::RectF PageLayoutEngine::pageRect(core::PageIndex pageIndex) const {
    for (const auto& item : items_) {
        if (item.pageIndex == pageIndex) {
            return item.rect;
        }
    }
    return {};
}

} // namespace openpdf::rendering
