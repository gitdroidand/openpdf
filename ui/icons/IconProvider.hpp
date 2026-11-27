#pragma once

#include <QColor>
#include <QIcon>

namespace openpdf::ui {

enum class AppIcon {
    Home,
    Folder,
    Import,
    Search,
    Bookmark,
    Pages,
    Outline,
    Attachments,
    Inspector,
    ZoomIn,
    ZoomOut,
    FitWidth,
    FitPage,
    Rotate,
    Fullscreen,
    Theme,
    PanelLeft,
    PanelRight
};

class IconProvider {
public:
    [[nodiscard]] static QIcon icon(AppIcon id, const QColor& color, int size = 18);
};

} // namespace openpdf::ui
