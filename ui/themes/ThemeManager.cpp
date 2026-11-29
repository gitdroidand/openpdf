#include "themes/ThemeManager.hpp"

namespace openpdf::ui {

ThemeManager::ThemeManager(QObject* parent)
    : QObject(parent)
    , tokens_(darkTokens()) {}

ThemeTokens ThemeManager::lightTokens() {
    return ThemeTokens{
        .appBackground = QColor("#F8F8F7"),
        .primarySurface = QColor("#FFFFFF"),
        .secondarySurface = QColor("#F3F3F1"),
        .tertiarySurface = QColor("#ECECE9"),
        .primaryText = QColor("#222222"),
        .secondaryText = QColor("#707070"),
        .subtleBorder = QColor("#E8E8E5"),
        .hoverSurface = QColor("#F0F0EE"),
        .accent = QColor("#C62828"),
        .accentText = QColor("#FFFFFF")
    };
}

ThemeTokens ThemeManager::darkTokens() {
    return ThemeTokens{
        .appBackground = QColor("#101010"),
        .primarySurface = QColor("#171717"),
        .secondarySurface = QColor("#202020"),
        .tertiarySurface = QColor("#282828"),
        .primaryText = QColor("#F0F0EE"),
        .secondaryText = QColor("#A0A09C"),
        .subtleBorder = QColor("#303030"),
        .hoverSurface = QColor("#252525"),
        .accent = QColor("#E53935"),
        .accentText = QColor("#FFFFFF")
    };
}

void ThemeManager::setTheme(core::ThemeMode mode) {
    if (currentTheme_ == mode) return;
    currentTheme_ = mode;
    tokens_ = (mode == core::ThemeMode::Light) ? lightTokens() : darkTokens();
    emit themeChanged(mode);
}

void ThemeManager::toggleTheme() {
    setTheme(currentTheme_ == core::ThemeMode::Light ? core::ThemeMode::Dark : core::ThemeMode::Light);
}

QString ThemeManager::buildStylesheet() const {
    const auto& t = tokens_;
    return QString(R"(
        QMainWindow, QWidget {
            background-color: %1;
            color: %5;
            font-family: "Segoe UI", "Inter", sans-serif;
            font-size: 13px;
        }
        QTabWidget::pane {
            border: 1px solid %7;
            background-color: %1;
        }
        QTabBar::tab {
            background-color: %3;
            color: %6;
            padding: 7px 14px;
            border: 1px solid %7;
            border-bottom: none;
            border-top-left-radius: 6px;
            border-top-right-radius: 6px;
            margin-right: 2px;
        }
        QTabBar::tab:selected {
            background-color: %2;
            color: %5;
            font-weight: 600;
        }
        QTabBar::tab:hover:!selected {
            background-color: %8;
        }
        QPushButton, QToolButton {
            background-color: %3;
            color: %5;
            border: 1px solid %7;
            border-radius: 6px;
            padding: 5px 10px;
        }
        QPushButton:hover, QToolButton:hover {
            background-color: %8;
        }
        QPushButton:checked, QToolButton:checked {
            background-color: %4;
            border-color: %9;
        }
        QPushButton#PrimaryButton {
            background-color: %9;
            color: %10;
            border: none;
            font-weight: 600;
        }
        QToolButton#PrimaryButton {
            background-color: %9;
            color: %10;
            border: none;
            font-weight: 600;
            padding: 5px 12px;
        }
        QProgressBar {
            background-color: %3;
            border: 1px solid %7;
            border-radius: 4px;
        }
        QProgressBar::chunk {
            background-color: %9;
            border-radius: 3px;
        }
        QMenu {
            background-color: %2;
            color: %5;
            border: 1px solid %7;
            padding: 4px;
        }
        QMenu::item {
            padding: 6px 24px 6px 10px;
            border-radius: 4px;
        }
        QMenu::item:selected {
            background-color: %4;
        }
        QMenu::separator {
            height: 1px;
            background-color: %7;
            margin: 4px 8px;
        }
        QMenuBar {
            background-color: %1;
            color: %5;
        }
        QMenuBar::item:selected {
            background-color: %3;
            border-radius: 4px;
        }
        QListView {
            background: transparent;
            border: none;
            outline: none;
        }
        QLineEdit, QSpinBox, QComboBox {
            background-color: %2;
            color: %5;
            border: 1px solid %7;
            border-radius: 6px;
            padding: 4px 8px;
        }
        QListWidget, QTreeWidget {
            background-color: %2;
            color: %5;
            border: 1px solid %7;
            border-radius: 6px;
            outline: none;
        }
        QListWidget::item, QTreeWidget::item {
            padding: 6px 8px;
            border-radius: 4px;
        }
        QListWidget::item:hover, QTreeWidget::item:hover {
            background-color: %8;
        }
        QListWidget::item:selected, QTreeWidget::item:selected {
            background-color: %4;
            color: %5;
        }
        QScrollBar:vertical, QScrollBar:horizontal {
            background: transparent;
            width: 10px;
            height: 10px;
        }
        QScrollBar::handle:vertical, QScrollBar::handle:horizontal {
            background: %7;
            border-radius: 5px;
            min-height: 24px;
            min-width: 24px;
        }
        QFrame#PanelSurface {
            background-color: %2;
            border: 1px solid %7;
            border-radius: 8px;
        }
        QToolTip {
            background-color: %3;
            color: %5;
            border: 1px solid %7;
            border-radius: 4px;
            padding: 4px 8px;
        }
    )")
        .arg(t.appBackground.name())
        .arg(t.primarySurface.name())
        .arg(t.secondarySurface.name())
        .arg(t.tertiarySurface.name())
        .arg(t.primaryText.name())
        .arg(t.secondaryText.name())
        .arg(t.subtleBorder.name())
        .arg(t.hoverSurface.name())
        .arg(t.accent.name())
        .arg(t.accentText.name());
}

} // namespace openpdf::ui
