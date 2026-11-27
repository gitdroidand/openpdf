#pragma once

#include "openpdf/core/Types.hpp"
#include <QColor>
#include <QObject>
#include <QString>

namespace openpdf::ui {

struct ThemeTokens {
    QColor appBackground;
    QColor primarySurface;
    QColor secondarySurface;
    QColor tertiarySurface;
    QColor primaryText;
    QColor secondaryText;
    QColor subtleBorder;
    QColor hoverSurface;
    QColor accent;
    QColor accentText;
};

class ThemeManager : public QObject {
    Q_OBJECT
public:
    explicit ThemeManager(QObject* parent = nullptr);

    [[nodiscard]] core::ThemeMode currentTheme() const noexcept { return currentTheme_; }
    [[nodiscard]] const ThemeTokens& tokens() const noexcept { return tokens_; }
    [[nodiscard]] QString buildStylesheet() const;

    void setTheme(core::ThemeMode mode);
    void toggleTheme();

signals:
    void themeChanged(openpdf::core::ThemeMode mode);

private:
    static ThemeTokens lightTokens();
    static ThemeTokens darkTokens();

    core::ThemeMode currentTheme_{core::ThemeMode::Dark};
    ThemeTokens tokens_;
};

} // namespace openpdf::ui
