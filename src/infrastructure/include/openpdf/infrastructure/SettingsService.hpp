#pragma once

#include "openpdf/core/Types.hpp"
#include <QSettings>
#include <QStringList>
#include <string>
#include <vector>

namespace openpdf::infrastructure {

class SettingsService {
public:
    SettingsService();

    [[nodiscard]] core::ThemeMode themeMode() const;
    void setThemeMode(core::ThemeMode mode);

    [[nodiscard]] core::ReadingBackground readingBackground() const;
    void setReadingBackground(core::ReadingBackground bg);

    [[nodiscard]] bool leftPanelVisible() const;
    void setLeftPanelVisible(bool visible);

    [[nodiscard]] bool rightPanelVisible() const;
    void setRightPanelVisible(bool visible);

    [[nodiscard]] std::vector<std::string> indexedFolders() const;
    void setIndexedFolders(const std::vector<std::string>& folders);

private:
    mutable QSettings settings_;
};

} // namespace openpdf::infrastructure
