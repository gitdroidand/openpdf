#include "openpdf/infrastructure/SettingsService.hpp"

namespace openpdf::infrastructure {

SettingsService::SettingsService()
    : settings_("OpenPDFSuite", "OpenPDFSuite") {}

core::ThemeMode SettingsService::themeMode() const {
    const int val = settings_.value("ui/themeMode", static_cast<int>(core::ThemeMode::Dark)).toInt();
    return val == static_cast<int>(core::ThemeMode::Light) ? core::ThemeMode::Light : core::ThemeMode::Dark;
}

void SettingsService::setThemeMode(core::ThemeMode mode) {
    settings_.setValue("ui/themeMode", static_cast<int>(mode));
}

core::ReadingBackground SettingsService::readingBackground() const {
    const int val = settings_.value("reader/background", static_cast<int>(core::ReadingBackground::Light)).toInt();
    if (val == static_cast<int>(core::ReadingBackground::Sepia)) return core::ReadingBackground::Sepia;
    if (val == static_cast<int>(core::ReadingBackground::Dark)) return core::ReadingBackground::Dark;
    return core::ReadingBackground::Light;
}

void SettingsService::setReadingBackground(core::ReadingBackground bg) {
    settings_.setValue("reader/background", static_cast<int>(bg));
}

bool SettingsService::leftPanelVisible() const {
    return settings_.value("ui/leftPanelVisible", true).toBool();
}

void SettingsService::setLeftPanelVisible(bool visible) {
    settings_.setValue("ui/leftPanelVisible", visible);
}

bool SettingsService::rightPanelVisible() const {
    return settings_.value("ui/rightPanelVisible", true).toBool();
}

void SettingsService::setRightPanelVisible(bool visible) {
    settings_.setValue("ui/rightPanelVisible", visible);
}

std::vector<std::string> SettingsService::indexedFolders() const {
    const QStringList list = settings_.value("library/indexedFolders").toStringList();
    std::vector<std::string> result;
    result.reserve(list.size());
    for (const auto& s : list) {
        result.push_back(s.toStdString());
    }
    return result;
}

void SettingsService::setIndexedFolders(const std::vector<std::string>& folders) {
    QStringList list;
    list.reserve(static_cast<qsizetype>(folders.size()));
    for (const auto& f : folders) {
        list.append(QString::fromStdString(f));
    }
    settings_.setValue("library/indexedFolders", list);
}

} // namespace openpdf::infrastructure
