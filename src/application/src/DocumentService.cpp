#include "openpdf/application/DocumentService.hpp"
#include "openpdf/infrastructure/DocumentIdentity.hpp"

namespace openpdf::application {

DocumentService::DocumentService(
    std::shared_ptr<engine::IPdfEngine> engine,
    std::shared_ptr<workspace::LibraryService> library,
    std::shared_ptr<infrastructure::SqliteWorkspaceRepository> repo)
    : engine_(std::move(engine))
    , library_(std::move(library))
    , repo_(std::move(repo)) {}

bool DocumentService::isEngineAvailable() const noexcept {
    return engine_ && engine_->isAvailable();
}

std::string DocumentService::engineStatusMessage() const {
    if (!engine_) return "No PDF engine configured.";
    if (engine_->isAvailable()) {
        return engine_->engineName() + " (" + engine_->engineVersion() + ")";
    }
    return engine_->unavailableReason();
}

core::Result<OpenedDocumentSession> DocumentService::openDocument(
    const std::filesystem::path& filePath,
    const std::string& password) {
    if (!engine_) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::EngineUnavailable,
            "No PDF engine configured."));
    }

    auto idRes = infrastructure::DocumentIdentity::computeId(filePath);
    if (!idRes.has_value()) {
        return std::unexpected(idRes.error());
    }

    engine::OpenDocumentOptions opts;
    opts.password = password;
    auto docRes = engine_->openDocument(filePath, opts);
    if (!docRes.has_value()) {
        return std::unexpected(docRes.error());
    }

    const auto meta = (*docRes)->metadata();
    std::string documentId = *idRes;
    if (auto registered = library_->registerDocument(filePath, meta, true, *docRes); registered.has_value()) {
        documentId = registered->documentId;
    }

    auto posRes = repo_->loadReadingPosition(documentId);
    std::optional<domain::ReadingPosition> lastPos = posRes.has_value() ? *posRes : std::nullopt;

    return OpenedDocumentSession{
        documentId,
        filePath,
        std::move(*docRes),
        std::move(lastPos)
    };
}

core::VoidResult DocumentService::saveReadingPosition(const domain::ReadingPosition& pos) {
    return repo_->saveReadingPosition(pos);
}

core::Result<std::vector<domain::Bookmark>> DocumentService::bookmarksFor(const std::string& documentId) const {
    return repo_->bookmarksForDocument(documentId);
}

core::VoidResult DocumentService::addBookmark(const domain::Bookmark& bookmark) {
    return repo_->addBookmark(bookmark);
}

core::VoidResult DocumentService::removeBookmark(const std::string& bookmarkId) {
    return repo_->removeBookmark(bookmarkId);
}

} // namespace openpdf::application
