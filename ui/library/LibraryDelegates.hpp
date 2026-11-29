#pragma once

#include "themes/ThemeManager.hpp"
#include <QStyledItemDelegate>

namespace openpdf::ui {

class LibraryGridDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit LibraryGridDelegate(ThemeManager* themeManager, QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

private:
    ThemeManager* themeManager_;
};

class LibraryListDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit LibraryListDelegate(ThemeManager* themeManager, QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    [[nodiscard]] QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

private:
    ThemeManager* themeManager_;
};

} // namespace openpdf::ui
