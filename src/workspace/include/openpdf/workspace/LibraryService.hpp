#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/domain/LibraryEntry.hpp"
#include "openpdf/engine/IPdfEngine.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include <QFuture>
#include <filesystem>
#include <memory>
#include <vector>

namespace openpdf::workspace {

class LibraryService {
public:
    LibraryService(
        std::shared_ptr<infrastructure::SqliteWorkspaceRepository> repo,
        std::shared_ptr<infrastructure::SettingsService> settings,
        std::shared_ptr<engine::IPdfEngine> engine = nullptr,
        std::filesystem::path thumbnailDir = {});

    [[nodiscard]] std::filesystem::path thumbnailPathFor(const std::string& documentId) const;

    [[nodiscard]] core::Result<domain::LibraryEntry> registerFile(
        const std::filesystem::path& filePath,
        const std::string& title = {},
        int pageCount = 0,
        bool markOpened = false);

    [[nodiscard]] QFuture<std::vector<domain::LibraryEntry>> scanFoldersAsync(const std::vector<std::string>& folders);
    int commitScannedEntries(const std::vector<domain::LibraryEntry>& entries);
    void refreshAvailability();

    [[nodiscard]] core::Result<std::vector<domain::LibraryEntry>> allEntries() const;
    [[nodiscard]] core::Result<std::vector<domain::LibraryEntry>> recentDocuments(int limit = 15) const;
    [[nodiscard]] core::Result<std::vector<domain::LibraryEntry>> pinnedDocuments() const;
    [[nodiscard]] core::VoidResult setPinned(const std::string& documentId, bool pinned);

private:
    std::shared_ptr<infrastructure::SqliteWorkspaceRepository> repo_;
    std::shared_ptr<infrastructure::SettingsService> settings_;
    std::shared_ptr<engine::IPdfEngine> engine_;
    std::filesystem::path thumbnailDir_;
};

} // namespace openpdf::workspace
