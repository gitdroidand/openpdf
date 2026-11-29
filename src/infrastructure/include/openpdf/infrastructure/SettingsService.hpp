#pragma once

#include "openpdf/core/Types.hpp"
#include "openpdf/domain/LibraryEntry.hpp"
#include <QSettings>
#include <QStringList>
#include <string>
#include <vector>

namespace openpdf::infrastructure {

class SettingsService {
public:
    explicit SettingsService(
        const QString& organization = QStringLiteral("OpenPDFSuite"),
        const QString& application = QStringLiteral("OpenPDFSuite"));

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

    [[nodiscard]] domain::LibraryViewMode libraryViewMode() const;
    void setLibraryViewMode(domain::LibraryViewMode mode);

    [[nodiscard]] domain::LibrarySortCriteria librarySortCriteria() const;
    void setLibrarySortCriteria(domain::LibrarySortCriteria criteria);

    [[nodiscard]] bool librarySortAscending() const;
    void setLibrarySortAscending(bool ascending);

    [[nodiscard]] bool pdfHandlerRegistrationAttempted() const;
    void setPdfHandlerRegistrationAttempted(bool attempted);

private:
    mutable QSettings settings_;
};

} // namespace openpdf::infrastructure
