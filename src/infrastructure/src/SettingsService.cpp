#include "openpdf/infrastructure/SettingsService.hpp"

namespace openpdf::infrastructure {

SettingsService::SettingsService(const QString& organization, const QString& application)
    : settings_(organization, application) {}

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

domain::LibraryViewMode SettingsService::libraryViewMode() const {
    const int value = settings_.value("library/viewMode", static_cast<int>(domain::LibraryViewMode::Grid)).toInt();
    return value == static_cast<int>(domain::LibraryViewMode::List)
               ? domain::LibraryViewMode::List
               : domain::LibraryViewMode::Grid;
}

void SettingsService::setLibraryViewMode(domain::LibraryViewMode mode) {
    settings_.setValue("library/viewMode", static_cast<int>(mode));
}

domain::LibrarySortCriteria SettingsService::librarySortCriteria() const {
    const int value = settings_.value("library/sortCriteria", static_cast<int>(domain::LibrarySortCriteria::DateAdded)).toInt();
    if (value < static_cast<int>(domain::LibrarySortCriteria::Name) ||
        value > static_cast<int>(domain::LibrarySortCriteria::PageCount)) {
        return domain::LibrarySortCriteria::DateAdded;
    }
    return static_cast<domain::LibrarySortCriteria>(value);
}

void SettingsService::setLibrarySortCriteria(domain::LibrarySortCriteria criteria) {
    settings_.setValue("library/sortCriteria", static_cast<int>(criteria));
}

bool SettingsService::librarySortAscending() const {
    return settings_.value("library/sortAscending", false).toBool();
}

void SettingsService::setLibrarySortAscending(bool ascending) {
    settings_.setValue("library/sortAscending", ascending);
}

bool SettingsService::pdfHandlerRegistrationAttempted() const {
    return settings_.value("platform/pdfHandlerRegistrationAttempted", false).toBool();
}

void SettingsService::setPdfHandlerRegistrationAttempted(bool attempted) {
    settings_.setValue("platform/pdfHandlerRegistrationAttempted", attempted);
}

} // namespace openpdf::infrastructure
