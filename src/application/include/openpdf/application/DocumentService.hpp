#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/domain/Bookmark.hpp"
#include "openpdf/domain/ReadingPosition.hpp"
#include "openpdf/engine/IPdfDocument.hpp"
#include "openpdf/engine/IPdfEngine.hpp"
#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include "openpdf/workspace/LibraryService.hpp"
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace openpdf::application {

struct OpenedDocumentSession {
    std::string documentId;
    std::filesystem::path filePath;
    std::shared_ptr<engine::IPdfDocument> document;
    std::optional<domain::ReadingPosition> lastPosition;
};

class DocumentService {
public:
    DocumentService(
        std::shared_ptr<engine::IPdfEngine> engine,
        std::shared_ptr<workspace::LibraryService> library,
        std::shared_ptr<infrastructure::SqliteWorkspaceRepository> repo);

    [[nodiscard]] bool isEngineAvailable() const noexcept;
    [[nodiscard]] std::string engineStatusMessage() const;

    [[nodiscard]] core::Result<OpenedDocumentSession> openDocument(
        const std::filesystem::path& filePath,
        const std::string& password = {});

    [[nodiscard]] core::VoidResult saveReadingPosition(const domain::ReadingPosition& pos);
    [[nodiscard]] core::Result<std::vector<domain::Bookmark>> bookmarksFor(const std::string& documentId) const;
    [[nodiscard]] core::VoidResult addBookmark(const domain::Bookmark& bookmark);
    [[nodiscard]] core::VoidResult removeBookmark(const std::string& bookmarkId);

private:
    std::shared_ptr<engine::IPdfEngine> engine_;
    std::shared_ptr<workspace::LibraryService> library_;
    std::shared_ptr<infrastructure::SqliteWorkspaceRepository> repo_;
};

} // namespace openpdf::application
