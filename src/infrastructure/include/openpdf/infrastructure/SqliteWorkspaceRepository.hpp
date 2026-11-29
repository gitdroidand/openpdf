#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/domain/Bookmark.hpp"
#include "openpdf/domain/LibraryEntry.hpp"
#include "openpdf/domain/ReadingPosition.hpp"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace openpdf::infrastructure {

class SqliteWorkspaceRepository {
public:
    explicit SqliteWorkspaceRepository(const std::filesystem::path& dbPath);
    ~SqliteWorkspaceRepository();

    SqliteWorkspaceRepository(const SqliteWorkspaceRepository&) = delete;
    SqliteWorkspaceRepository& operator=(const SqliteWorkspaceRepository&) = delete;

    [[nodiscard]] core::VoidResult initialize();

    // Library entries
    [[nodiscard]] core::VoidResult upsertLibraryEntry(const domain::LibraryEntry& entry);
    [[nodiscard]] core::Result<std::vector<domain::LibraryEntry>> allLibraryEntries() const;
    [[nodiscard]] core::Result<std::vector<domain::LibraryEntry>> recentDocuments(int limit = 20) const;
    [[nodiscard]] core::Result<std::vector<domain::LibraryEntry>> pinnedDocuments() const;
    [[nodiscard]] core::Result<std::optional<domain::LibraryEntry>> libraryEntry(const std::string& documentId) const;
    [[nodiscard]] core::VoidResult setPinned(const std::string& documentId, bool pinned);
    [[nodiscard]] core::VoidResult setAvailability(const std::string& documentId, bool available);
    [[nodiscard]] core::VoidResult setThumbnailRef(const std::string& documentId, const std::string& thumbnailRef);
    [[nodiscard]] core::VoidResult setLastReadPage(const std::string& documentId, int pageIndex);
    [[nodiscard]] core::VoidResult setFolderRoot(const std::string& documentId, const std::string& folderRoot);
    [[nodiscard]] core::VoidResult removeLibraryEntry(const std::string& documentId);

    // Registered folders
    [[nodiscard]] core::VoidResult addIndexedFolder(const std::string& path);
    [[nodiscard]] core::VoidResult removeIndexedFolder(const std::string& path);
    [[nodiscard]] core::Result<std::vector<std::string>> indexedFolders() const;

    // Reading positions
    [[nodiscard]] core::VoidResult saveReadingPosition(const domain::ReadingPosition& pos);
    [[nodiscard]] core::Result<std::optional<domain::ReadingPosition>> loadReadingPosition(const std::string& documentId) const;

    // Bookmarks
    [[nodiscard]] core::VoidResult addBookmark(const domain::Bookmark& bookmark);
    [[nodiscard]] core::VoidResult removeBookmark(const std::string& bookmarkId);
    [[nodiscard]] core::Result<std::vector<domain::Bookmark>> bookmarksForDocument(const std::string& documentId) const;

private:
    [[nodiscard]] core::VoidResult ensureColumn(
        const char* table,
        const char* column,
        const char* definition);

    std::filesystem::path dbPath_;
    std::string connectionName_;
};

} // namespace openpdf::infrastructure
