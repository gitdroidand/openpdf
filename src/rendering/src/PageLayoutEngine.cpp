#include "openpdf/rendering/PageLayoutEngine.hpp"
#include <algorithm>
#include <cmath>

namespace openpdf::rendering {

namespace {
constexpr double kEpsilon = 1e-9;

bool nearlyEqual(double a, double b) noexcept {
    return std::abs(a - b) <= kEpsilon;
}
} // namespace

void PageLayoutEngine::setPageSizes(std::vector<core::SizeF> pageSizesPoints) {
    pageSizesPoints_ = std::move(pageSizesPoints);
    currentPage_ = std::clamp(
        currentPage_, 0, std::max(0, static_cast<int>(pageSizesPoints_.size()) - 1));
    recalculate();
}

void PageLayoutEngine::setViewportSize(core::SizeF viewportSizePx) {
    if (nearlyEqual(viewportSizePx.width, viewportSizePx_.width) &&
        nearlyEqual(viewportSizePx.height, viewportSizePx_.height)) {
        return;
    }
    viewportSizePx_ = viewportSizePx;
    recalculate();
}

void PageLayoutEngine::setConfig(const LayoutConfig& config) {
    if (config == config_) {
        return;
    }
    config_ = config;
    recalculate();
}

void PageLayoutEngine::configure(
    const LayoutConfig& config,
    core::SizeF viewportSizePx,
    std::vector<core::SizeF> pageSizesPoints) {
    config_ = config;
    viewportSizePx_ = viewportSizePx;
    pageSizesPoints_ = std::move(pageSizesPoints);
    currentPage_ = std::clamp(
        currentPage_, 0, std::max(0, static_cast<int>(pageSizesPoints_.size()) - 1));
    recalculate();
}

void PageLayoutEngine::setCurrentPage(core::PageIndex pageIndex) {
    const int clamped = std::clamp(
        pageIndex, 0, std::max(0, static_cast<int>(pageSizesPoints_.size()) - 1));
    if (clamped == currentPage_) {
        return;
    }
    currentPage_ = clamped;
    // Continuous geometry does not depend on the current page. Avoid a full
    // document re-layout on every page change.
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

std::size_t PageLayoutEngine::firstItemEndingAtOrAfter(double y) const noexcept {
    const auto it = std::lower_bound(itemBottoms_.begin(), itemBottoms_.end(), y);
    return static_cast<std::size_t>(std::distance(itemBottoms_.begin(), it));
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

    const int pageCount = static_cast<int>(pageSizesPoints_.size());
    const int idx = std::clamp(currentPage_, 0, pageCount - 1);

    auto spreadWidth = [&](int first, int second) -> std::pair<double, double> {
        auto r1 = rotatedSizePoints(pageSizesPoints_[first], config_.rotation);
        double width = r1.width;
        double height = r1.height;
        if (second >= 0 && second < pageCount) {
            auto r2 = rotatedSizePoints(pageSizesPoints_[second], config_.rotation);
            width += r2.width + config_.pageSpacing / ptToPx;
            height = std::max(height, r2.height);
        }
        return {width, height};
    };

    auto spreadForCurrentPage = [&]() -> std::pair<int, int> {
        switch (config_.viewMode) {
        case core::ViewMode::SinglePage:
            return {idx, -1};
        case core::ViewMode::TwoPage: {
            const int left = (idx % 2 == 0) ? idx : idx - 1;
            return {left, left + 1};
        }
        case core::ViewMode::CoverPage:
            if (idx == 0) {
                return {0, -1};
            }
            {
                const int left = 1 + ((idx - 1) / 2) * 2;
                return {left, left + 1};
            }
        case core::ViewMode::Continuous:
        default:
            return {-1, -1};
        }
    };

    double refW = 0.0;
    double refH = 0.0;
    if (config_.viewMode == core::ViewMode::Continuous) {
        for (const auto& sz : pageSizesPoints_) {
            auto r = rotatedSizePoints(sz, config_.rotation);
            refW = std::max(refW, r.width);
            refH = std::max(refH, r.height);
        }
    } else {
        const auto [first, second] = spreadForCurrentPage();
        auto [width, height] = spreadWidth(first, second);
        refW = width;
        refH = height;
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
    itemBottoms_.clear();
    pageToItem_.clear();

    if (pageSizesPoints_.empty()) {
        totalContentSize_ = {0.0, 0.0};
        effectiveZoom_ = config_.zoomFactor;
        return;
    }

    effectiveZoom_ = computeEffectiveZoom();
    const double scale = (config_.dpi / 72.0) * effectiveZoom_;
    const int pageCount = static_cast<int>(pageSizesPoints_.size());
    const int idx = std::clamp(currentPage_, 0, pageCount - 1);

    auto appendItem = [&](core::PageIndex pageIndex, core::RectF rect) {
        items_.push_back({pageIndex, rect});
    };

    auto layoutSingle = [&](int pageIndex) {
        const auto r = rotatedSizePoints(pageSizesPoints_[pageIndex], config_.rotation);
        const double w = std::max(1.0, r.width * scale);
        const double h = std::max(1.0, r.height * scale);
        const double contentW = std::max(viewportSizePx_.width, w + 2.0 * config_.horizontalMargin);
        const double contentH = std::max(viewportSizePx_.height, h + 2.0 * config_.verticalMargin);
        appendItem(pageIndex, {(contentW - w) * 0.5, (contentH - h) * 0.5, w, h});
        totalContentSize_ = {contentW, contentH};
    };

    auto layoutSpread = [&](int leftIdx, int rightIdx, bool hasRight) {
        const auto r1 = rotatedSizePoints(pageSizesPoints_[leftIdx], config_.rotation);
        const double w1 = std::max(1.0, r1.width * scale);
        const double h1 = std::max(1.0, r1.height * scale);

        double totalW = w1;
        double maxH = h1;
        double w2 = 0.0;
        double h2 = 0.0;
        if (hasRight) {
            const auto r2 = rotatedSizePoints(pageSizesPoints_[rightIdx], config_.rotation);
            w2 = std::max(1.0, r2.width * scale);
            h2 = std::max(1.0, r2.height * scale);
            totalW += config_.pageSpacing + w2;
            maxH = std::max(maxH, h2);
        }

        const double contentW = std::max(viewportSizePx_.width, totalW + 2.0 * config_.horizontalMargin);
        const double contentH = std::max(viewportSizePx_.height, maxH + 2.0 * config_.verticalMargin);
        const double startX = (contentW - totalW) * 0.5;
        const double startY = (contentH - maxH) * 0.5;

        appendItem(leftIdx, {startX, startY + (maxH - h1) * 0.5, w1, h1});
        if (hasRight) {
            appendItem(rightIdx, {startX + w1 + config_.pageSpacing, startY + (maxH - h2) * 0.5, w2, h2});
        }
        totalContentSize_ = {contentW, contentH};
    };

    if (config_.viewMode == core::ViewMode::SinglePage) {
        layoutSingle(idx);
    } else if (config_.viewMode == core::ViewMode::TwoPage) {
        const int leftIdx = (idx % 2 == 0) ? idx : idx - 1;
        const int rightIdx = leftIdx + 1;
        layoutSpread(leftIdx, rightIdx, rightIdx < pageCount);
    } else if (config_.viewMode == core::ViewMode::CoverPage) {
        if (idx == 0) {
            layoutSingle(0);
        } else {
            const int leftIdx = 1 + ((idx - 1) / 2) * 2;
            const int rightIdx = leftIdx + 1;
            layoutSpread(leftIdx, rightIdx, rightIdx < pageCount);
        }
    } else {
        // Continuous mode: lay out each page once and index it by page number.
        double maxPageW = 0.0;
        for (const auto& sz : pageSizesPoints_) {
            const auto r = rotatedSizePoints(sz, config_.rotation);
            maxPageW = std::max(maxPageW, r.width * scale);
        }

        const double contentW = std::max(viewportSizePx_.width, maxPageW + 2.0 * config_.horizontalMargin);
        double y = config_.verticalMargin;
        items_.reserve(static_cast<std::size_t>(pageCount));
        pageToItem_.assign(static_cast<std::size_t>(pageCount), -1);

        for (int i = 0; i < pageCount; ++i) {
            const auto r = rotatedSizePoints(pageSizesPoints_[i], config_.rotation);
            const double w = std::max(1.0, r.width * scale);
            const double h = std::max(1.0, r.height * scale);
            const double x = (contentW - w) * 0.5;
            pageToItem_[static_cast<std::size_t>(i)] = static_cast<int>(items_.size());
            appendItem(i, {x, y, w, h});
            y += h + config_.pageSpacing;
        }

        const double contentH = std::max(viewportSizePx_.height, y - config_.pageSpacing + config_.verticalMargin);
        totalContentSize_ = {contentW, contentH};
    }

    itemBottoms_.reserve(items_.size());
    for (const auto& item : items_) {
        itemBottoms_.push_back(item.rect.y + item.rect.height);
    }
}

std::vector<core::PageIndex> PageLayoutEngine::visiblePages(const core::RectF& viewportRect) const {
    std::vector<core::PageIndex> result;
    if (items_.empty()) {
        return result;
    }

    const double vpTop = viewportRect.y;
    const double vpBottom = viewportRect.y + viewportRect.height;

    if (config_.viewMode != core::ViewMode::Continuous) {
        for (const auto& item : items_) {
            const double itemBottom = item.rect.y + item.rect.height;
            if (itemBottom >= vpTop && item.rect.y <= vpBottom) {
                result.push_back(item.pageIndex);
            }
        }
        return result;
    }

    // Binary search for the first page whose bottom edge is at or below the
    // viewport top, then walk only the visible slice.
    std::size_t index = firstItemEndingAtOrAfter(vpTop);
    while (index < items_.size() && items_[index].rect.y <= vpBottom) {
        result.push_back(items_[index].pageIndex);
        ++index;
    }
    return result;
}

core::PageIndex PageLayoutEngine::primaryPageAt(double scrollY) const {
    if (items_.empty()) return 0;

    const double target = scrollY + 20.0;
    if (config_.viewMode == core::ViewMode::Continuous) {
        const std::size_t index = firstItemEndingAtOrAfter(target);
        if (index >= items_.size()) {
            return items_.back().pageIndex;
        }
        return items_[index].pageIndex;
    }

    for (const auto& item : items_) {
        if (item.rect.y + item.rect.height >= target) {
            return item.pageIndex;
        }
    }
    return items_.back().pageIndex;
}

core::RectF PageLayoutEngine::pageRect(core::PageIndex pageIndex) const {
    if (pageIndex < 0 || pageIndex >= static_cast<int>(pageSizesPoints_.size())) {
        return {};
    }

    if (config_.viewMode == core::ViewMode::Continuous &&
        pageIndex < static_cast<int>(pageToItem_.size())) {
        const int itemIndex = pageToItem_[static_cast<std::size_t>(pageIndex)];
        if (itemIndex >= 0 && itemIndex < static_cast<int>(items_.size())) {
            return items_[static_cast<std::size_t>(itemIndex)].rect;
        }
        return {};
    }

    for (const auto& item : items_) {
        if (item.pageIndex == pageIndex) {
            return item.rect;
        }
    }
    return {};
}

core::SizeF PageLayoutEngine::pageSizePoints(core::PageIndex pageIndex) const {
    if (pageIndex < 0 || pageIndex >= static_cast<int>(pageSizesPoints_.size())) {
        return {};
    }
    return pageSizesPoints_[static_cast<std::size_t>(pageIndex)];
}

ScrollAnchor PageLayoutEngine::anchorAt(double scrollY) const {
    if (items_.empty()) {
        return {};
    }

    if (config_.viewMode == core::ViewMode::Continuous) {
        const double target = scrollY + 20.0;
        std::size_t index = firstItemEndingAtOrAfter(target);
        if (index >= items_.size()) {
            index = items_.size() - 1;
        }
        const auto& item = items_[index];
        const double height = std::max(1.0, item.rect.height);
        return {item.pageIndex, std::clamp((scrollY + 20.0 - item.rect.y) / height, 0.0, 1.0)};
    }

    const auto pageIndex = primaryPageAt(scrollY);
    const auto rect = pageRect(pageIndex);
    if (rect.height <= 0.0) {
        return {pageIndex, 0.0};
    }
    return {pageIndex, std::clamp((scrollY + 20.0 - rect.y) / rect.height, 0.0, 1.0)};
}

double PageLayoutEngine::scrollForAnchor(const ScrollAnchor& anchor) const {
    const auto rect = pageRect(anchor.pageIndex);
    if (rect.height <= 0.0) {
        return 0.0;
    }
    const double fraction = std::clamp(anchor.fraction, 0.0, 1.0);
    return std::max(0.0, rect.y + fraction * rect.height - 20.0);
}

} // namespace openpdf::rendering
