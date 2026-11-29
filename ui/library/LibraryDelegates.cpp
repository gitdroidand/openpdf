#include "library/LibraryDelegates.hpp"
#include "icons/IconProvider.hpp"
#include "library/LibraryModel.hpp"
#include <QDateTime>
#include <QFileInfo>
#include <QFontMetrics>
#include <QPainter>
#include <QPixmapCache>
#include <QStyle>

namespace openpdf::ui {

namespace {

QString formatFileSize(uint64_t bytes) {
    constexpr double kb = 1024.0;
    constexpr double mb = kb * 1024.0;
    constexpr double gb = mb * 1024.0;
    if (bytes >= static_cast<uint64_t>(gb)) {
        return QString::number(bytes / gb, 'f', 1) + QStringLiteral(" GB");
    }
    if (bytes >= static_cast<uint64_t>(mb)) {
        return QString::number(bytes / mb, 'f', 1) + QStringLiteral(" MB");
    }
    if (bytes >= static_cast<uint64_t>(kb)) {
        return QString::number(bytes / kb, 'f', 0) + QStringLiteral(" KB");
    }
    return QString::number(bytes) + QStringLiteral(" B");
}

QString formatDate(int64_t epochMs) {
    if (epochMs <= 0) return {};
    return QDateTime::fromMSecsSinceEpoch(epochMs).toString(QStringLiteral("MMM d, yyyy"));
}

QString formatPages(int pages) {
    if (pages <= 0) return QStringLiteral("PDF");
    return pages == 1 ? QStringLiteral("1 page") : QStringLiteral("%1 pages").arg(pages);
}

QPixmap loadThumbnail(const LibraryModel* model, const QModelIndex& index) {
    if (!model) return {};
    const auto* entry = model->entryAt(index.row());
    if (!entry) return {};
    const QString path = model->thumbnailPathFor(*entry);
    if (path.isEmpty() || !QFileInfo::exists(path)) return {};

    const QString key = QStringLiteral("library-thumb:") + path;
    QPixmap pixmap;
    if (QPixmapCache::find(key, &pixmap)) {
        return pixmap;
    }
    if (!pixmap.load(path)) return {};
    QPixmapCache::insert(key, pixmap);
    return pixmap;
}

void drawThumbnail(
    QPainter* painter,
    const QRectF& area,
    const QPixmap& pixmap,
    const ThemeTokens& tokens) {
    painter->save();
    painter->setPen(Qt::NoPen);
    painter->setBrush(tokens.secondarySurface);
    painter->drawRoundedRect(area, 6, 6);

    if (!pixmap.isNull()) {
        QSizeF target = pixmap.size();
        target.scale(area.size() - QSizeF(12, 12), Qt::KeepAspectRatio);
        const QRectF targetRect(
            area.center().x() - target.width() / 2.0,
            area.center().y() - target.height() / 2.0,
            target.width(),
            target.height());
        painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter->drawPixmap(targetRect, pixmap, pixmap.rect());
    } else {
        const int iconSize = 40;
        const QRect iconRect(
            static_cast<int>(area.center().x() - iconSize / 2.0),
            static_cast<int>(area.center().y() - iconSize / 2.0),
            iconSize,
            iconSize);
        IconProvider::icon(AppIcon::Document, tokens.secondaryText, iconSize)
            .paint(painter, iconRect);
    }
    painter->restore();
}

void drawPin(QPainter* painter, const QRect& rect, const ThemeTokens& tokens) {
    IconProvider::icon(AppIcon::Pin, tokens.accent, 14).paint(painter, rect);
}

} // namespace

LibraryGridDelegate::LibraryGridDelegate(ThemeManager* themeManager, QObject* parent)
    : QStyledItemDelegate(parent)
    , themeManager_(themeManager) {}

QSize LibraryGridDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const {
    return QSize(198, 272);
}

void LibraryGridDelegate::paint(
    QPainter* painter,
    const QStyleOptionViewItem& option,
    const QModelIndex& index) const {
    const auto& tokens = themeManager_->tokens();
    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;
    const bool pinned = index.data(LibraryModel::IsPinnedRole).toBool();
    const bool available = index.data(LibraryModel::IsAvailableRole).toBool();

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF card = QRectF(option.rect).adjusted(4, 4, -4, -4);
    QColor background = tokens.primarySurface;
    if (selected) background = tokens.tertiarySurface;
    else if (hovered) background = tokens.hoverSurface;

    painter->setPen(QPen(selected ? tokens.accent : tokens.subtleBorder, selected ? 1.5 : 1.0));
    painter->setBrush(background);
    painter->drawRoundedRect(card, 10, 10);

    const QRectF thumbArea(
        card.left() + 12,
        card.top() + 12,
        card.width() - 24,
        196);
    const auto* model = qobject_cast<const LibraryModel*>(index.model());
    drawThumbnail(painter, thumbArea, loadThumbnail(model, index), tokens);

    // Title
    const QString title = index.data(LibraryModel::TitleRole).toString();
    const QFont titleFont = [&]() {
        QFont font = option.font;
        font.setPointSizeF(option.font.pointSizeF() + 0.5);
        font.setWeight(QFont::DemiBold);
        return font;
    }();
    painter->setFont(titleFont);
    painter->setPen(tokens.primaryText);
    const QFontMetrics titleMetrics(titleFont);
    const QRect titleRect(
        static_cast<int>(card.left() + 12),
        static_cast<int>(thumbArea.bottom() + 10),
        static_cast<int>(card.width() - 24 - (pinned ? 20 : 0)),
        20);
    painter->drawText(
        titleRect,
        Qt::AlignLeft | Qt::AlignVCenter,
        titleMetrics.elidedText(title, Qt::ElideMiddle, titleRect.width()));

    if (pinned) {
        drawPin(painter, QRect(titleRect.right() + 2, titleRect.top() + 3, 14, 14), tokens);
    }

    // Secondary line
    const int pages = index.data(LibraryModel::PageCountRole).toInt();
    const QString modified = formatDate(index.data(LibraryModel::ModifiedRole).toLongLong());
    QString secondary = formatPages(pages);
    if (!modified.isEmpty()) secondary += QStringLiteral("  ·  ") + modified;

    QFont secondaryFont = option.font;
    secondaryFont.setPointSizeF(option.font.pointSizeF() - 0.5);
    painter->setFont(secondaryFont);
    painter->setPen(available ? tokens.secondaryText : tokens.accent);
    const QFontMetrics secondaryMetrics(secondaryFont);
    const QRect secondaryRect(
        static_cast<int>(card.left() + 12),
        titleRect.bottom() + 2,
        static_cast<int>(card.width() - 24),
        18);
    painter->drawText(
        secondaryRect,
        Qt::AlignLeft | Qt::AlignVCenter,
        secondaryMetrics.elidedText(
            available ? secondary : QStringLiteral("Unavailable"),
            Qt::ElideRight,
            secondaryRect.width()));

    painter->restore();
}

LibraryListDelegate::LibraryListDelegate(ThemeManager* themeManager, QObject* parent)
    : QStyledItemDelegate(parent)
    , themeManager_(themeManager) {}

QSize LibraryListDelegate::sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const {
    return QSize(240, 68);
}

void LibraryListDelegate::paint(
    QPainter* painter,
    const QStyleOptionViewItem& option,
    const QModelIndex& index) const {
    const auto& tokens = themeManager_->tokens();
    const bool selected = option.state & QStyle::State_Selected;
    const bool hovered = option.state & QStyle::State_MouseOver;
    const bool pinned = index.data(LibraryModel::IsPinnedRole).toBool();
    const bool available = index.data(LibraryModel::IsAvailableRole).toBool();

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF row = QRectF(option.rect).adjusted(2, 1, -2, -1);
    if (selected || hovered) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(selected ? tokens.tertiarySurface : tokens.hoverSurface);
        painter->drawRoundedRect(row, 6, 6);
    }
    painter->setPen(QPen(tokens.subtleBorder, 1));
    painter->drawLine(
        QPointF(row.left() + 8, row.bottom()),
        QPointF(row.right() - 8, row.bottom()));

    const QRectF thumbRect(row.left() + 10, row.top() + 7, 38, 52);
    const auto* model = qobject_cast<const LibraryModel*>(index.model());
    drawThumbnail(painter, thumbRect, loadThumbnail(model, index), tokens);

    const int textLeft = static_cast<int>(thumbRect.right() + 12);
    const int textRight = static_cast<int>(row.right() - (pinned ? 34 : 14));

    QFont titleFont = option.font;
    titleFont.setWeight(QFont::DemiBold);
    painter->setFont(titleFont);
    painter->setPen(tokens.primaryText);
    const QFontMetrics titleMetrics(titleFont);
    const QString title = index.data(LibraryModel::TitleRole).toString();
    painter->drawText(
        QRect(textLeft, static_cast<int>(row.top() + 9), textRight - textLeft, 20),
        Qt::AlignLeft | Qt::AlignVCenter,
        titleMetrics.elidedText(title, Qt::ElideMiddle, textRight - textLeft));

    const QString fileName = index.data(LibraryModel::FileNameRole).toString();
    const int pages = index.data(LibraryModel::PageCountRole).toInt();
    const auto size = index.data(LibraryModel::FileSizeRole).toULongLong();
    const QString modified = formatDate(index.data(LibraryModel::ModifiedRole).toLongLong());
    QStringList details;
    if (!fileName.isEmpty() && fileName != title) details << fileName;
    details << formatPages(pages);
    details << formatFileSize(size);
    if (!modified.isEmpty()) details << modified;

    QFont detailFont = option.font;
    detailFont.setPointSizeF(option.font.pointSizeF() - 0.5);
    painter->setFont(detailFont);
    painter->setPen(available ? tokens.secondaryText : tokens.accent);
    const QFontMetrics detailMetrics(detailFont);
    painter->drawText(
        QRect(textLeft, static_cast<int>(row.top() + 30), textRight - textLeft, 18),
        Qt::AlignLeft | Qt::AlignVCenter,
        detailMetrics.elidedText(
            available ? details.join(QStringLiteral("  ·  ")) : QStringLiteral("Unavailable"),
            Qt::ElideRight,
            textRight - textLeft));

    if (index.data(LibraryModel::LastReadPageRole).toInt() > 0) {
        painter->setPen(tokens.secondaryText);
        painter->drawText(
            QRect(textLeft, static_cast<int>(row.top() + 47), textRight - textLeft, 16),
            Qt::AlignLeft | Qt::AlignVCenter,
            QStringLiteral("Page %1").arg(index.data(LibraryModel::LastReadPageRole).toInt() + 1));
    }

    if (pinned) {
        drawPin(painter, QRect(textRight + 8, static_cast<int>(row.center().y()) - 8, 15, 15), tokens);
    }

    painter->restore();
}

} // namespace openpdf::ui
