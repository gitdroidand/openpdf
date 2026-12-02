#include "reader/PageListModel.hpp"
#include <QImage>
#include <QPixmap>
#include <algorithm>
#include <cmath>
#include <utility>

namespace openpdf::ui {

namespace {
constexpr int kThumbnailWidth = 120;
constexpr int kThumbnailScalePercent = 10;

rendering::RenderCacheKey thumbnailKey(
    const std::string& documentId,
    int pageIndex) {
    rendering::RenderCacheKey key;
    key.documentId = documentId;
    key.pageIndex = pageIndex;
    key.scalePercent = kThumbnailScalePercent;
    key.dprPercent = 100;
    key.rotation = core::Rotation::Deg0;
    key.background = core::ReadingBackground::Light;
    key.isThumbnail = true;
    return key;
}

QPixmap pixmapFromBitmap(const engine::RenderedBitmap& bitmap) {
    if (!bitmap.isValid()) return {};
    const QImage::Format format = bitmap.format == engine::PixelFormat::BGRA8888
        ? QImage::Format_ARGB32
        : QImage::Format_RGBA8888;
    QImage image(bitmap.pixels.data(), bitmap.width, bitmap.height, bitmap.strideBytes, format);
    return QPixmap::fromImage(image.copy());
}
} // namespace

PageListModel::PageListModel(
    std::shared_ptr<rendering::RenderCache> cache,
    std::shared_ptr<rendering::RenderScheduler> scheduler,
    QObject* parent)
    : QAbstractListModel(parent)
    , cache_(std::move(cache))
    , scheduler_(std::move(scheduler))
    , lifetime_(std::make_shared<AsyncLifetime>()) {}

PageListModel::~PageListModel() {
    {
        std::lock_guard lock(lifetime_->mutex);
        lifetime_->alive = false;
    }
    cancelPending();
}

void PageListModel::setDocument(
    const std::string& documentId,
    std::shared_ptr<engine::IPdfDocument> document,
    std::vector<core::SizeF> pageSizes) {
    beginResetModel();
    cancelPending();
    documentId_ = documentId;
    document_ = std::move(document);
    pageCount_ = document_ ? std::max(0, document_->pageCount()) : 0;
    pageSizes_ = std::move(pageSizes);
    if (document_ && pageCount_ > 0 && static_cast<int>(pageSizes_.size()) != pageCount_) {
        auto sizes = document_->pageSizes();
        if (sizes.has_value() && static_cast<int>(sizes->size()) == pageCount_) {
            pageSizes_ = std::move(*sizes);
        } else {
            pageSizes_.assign(static_cast<std::size_t>(pageCount_), core::SizeF{612.0, 792.0});
        }
    }
    endResetModel();
}

void PageListModel::clear() {
    beginResetModel();
    cancelPending();
    document_.reset();
    documentId_.clear();
    pageCount_ = 0;
    pageSizes_.clear();
    endResetModel();
}

int PageListModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : pageCount_;
}

QVariant PageListModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= pageCount_) {
        return {};
    }

    switch (role) {
    case Qt::DisplayRole:
        return QStringLiteral("Page %1").arg(index.row() + 1);
    case PageIndexRole:
        return index.row();
    case Qt::SizeHintRole:
        return QSize(kThumbnailWidth + 20, 160);
    case Qt::DecorationRole: {
        if (!cache_) return {};
        const auto key = thumbnailKey(documentId_, index.row());
        if (auto bitmap = cache_->getShared(key); bitmap) {
            return pixmapFromBitmap(*bitmap);
        }
        const_cast<PageListModel*>(this)->requestThumbnail(index.row());
        return {};
    }
    default:
        return {};
    }
}

void PageListModel::requestThumbnail(int pageIndex) {
    if (!document_ || !scheduler_ || pageIndex < 0 || pageIndex >= pageCount_) {
        return;
    }

    const auto key = thumbnailKey(documentId_, pageIndex);
    if (cache_ && cache_->getShared(key)) {
        return;
    }
    if (pending_.contains(key)) {
        return;
    }

    core::SizeF pageSize{612.0, 792.0};
    if (pageIndex < static_cast<int>(pageSizes_.size())) {
        pageSize = pageSizes_[static_cast<std::size_t>(pageIndex)];
    }
    const double baselineWidth = std::max(1.0, pageSize.width * (96.0 / 72.0));

    rendering::RenderRequest request;
    request.key = key;
    request.document = document_;
    request.options.dpi = 96.0;
    request.options.scale = static_cast<double>(kThumbnailWidth) / baselineWidth;
    request.options.rotation = core::Rotation::Deg0;
    request.options.backgroundColor = {255, 255, 255, 255};
    request.priority = 0;

    const std::string expectedDocument = documentId_;
    const int expectedPage = pageIndex;
    request.onComplete = [lifetime = lifetime_, model = this, expectedDocument, expectedPage](
                             const rendering::RenderCacheKey&, core::Result<engine::RenderedBitmap>) {
        postIfAlive(lifetime, model, [model, expectedDocument, expectedPage]() {
            model->onThumbnailReady(expectedDocument, expectedPage);
        });
    };

    pending_.insert(key);
    scheduler_->enqueue(std::move(request));
}

void PageListModel::onThumbnailReady(const std::string& documentId, int pageIndex) {
    pending_.erase(thumbnailKey(documentId, pageIndex));
    if (documentId != documentId_ || pageIndex < 0 || pageIndex >= pageCount_) {
        return;
    }
    const QModelIndex changed = index(pageIndex, 0);
    emit dataChanged(changed, changed, {Qt::DecorationRole});
    emit thumbnailLoaded(pageIndex);
}

void PageListModel::cancelPending() {
    if (scheduler_) {
        for (const auto& key : pending_) {
            scheduler_->cancel(key);
        }
    }
    pending_.clear();
}

} // namespace openpdf::ui
