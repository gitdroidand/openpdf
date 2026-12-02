#pragma once

#include "openpdf/engine/IPdfDocument.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "reader/AsyncLifetime.hpp"
#include <QAbstractListModel>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace openpdf::ui {

/// Lazy thumbnail model for the page navigator.
///
/// A model row exists for every page, but no per-page widget or list item is
/// allocated. Thumbnails are requested only when a view asks for a row's
/// decoration (i.e. when it becomes visible), and are served from the shared
/// render cache when available.
class PageListModel final : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        PageIndexRole = Qt::UserRole + 1
    };

    PageListModel(
        std::shared_ptr<rendering::RenderCache> cache,
        std::shared_ptr<rendering::RenderScheduler> scheduler,
        QObject* parent = nullptr);
    ~PageListModel() override;

    void setDocument(
        const std::string& documentId,
        std::shared_ptr<engine::IPdfDocument> document,
        std::vector<core::SizeF> pageSizes = {});
    void clear();

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

signals:
    void thumbnailLoaded(int pageIndex);

private:
    void requestThumbnail(int pageIndex);
    void onThumbnailReady(const std::string& documentId, int pageIndex);
    void cancelPending();

    std::shared_ptr<rendering::RenderCache> cache_;
    std::shared_ptr<rendering::RenderScheduler> scheduler_;
    std::shared_ptr<engine::IPdfDocument> document_;
    std::string documentId_;
    int pageCount_{0};
    std::vector<core::SizeF> pageSizes_;

    std::unordered_set<rendering::RenderCacheKey, rendering::RenderCacheKeyHash> pending_;
    AsyncLifetimePtr lifetime_;
};

} // namespace openpdf::ui
