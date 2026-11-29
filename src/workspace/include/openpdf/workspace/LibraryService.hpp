#pragma once

#include "openpdf/core/Error.hpp"
#include "openpdf/domain/LibraryEntry.hpp"
#include "openpdf/domain/DocumentMetadata.hpp"
#include "openpdf/engine/IPdfEngine.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include <QFuture>
#include <QObject>
#include <QString>
#include <atomic>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace openpdf::workspace {

/// Result of an asynchronous folder scan. Database writes are deliberately
/// kept out of the worker thread; the caller commits on the owning thread.
struct ScanResult {
    std::vector<domain::LibraryEntry> entries;
    std::vector<std::string> scannedFolders;      ///< Roots that were readable and fully enumerated.
    std::vector<std::string> unavailableFolders;  ///< Roots that were missing or inaccessible.
    int discoveredCount{0};
    int errorCount{0};
    bool cancelled{false};
};

class LibraryService : public QObject {
    Q_OBJECT
public:
    LibraryService(
        std::shared_ptr<infrastructure::SqliteWorkspaceRepository> repo,
        std::shared_ptr<infrastructure::SettingsService> settings,
        std::shared_ptr<engine::IPdfEngine> engine = nullptr,
        std::filesystem::path thumbnailDir = {},
        QObject* parent = nullptr);

    [[nodiscard]] std::filesystem::path thumbnailPathFor(const std::string& documentId) const;
    [[nodiscard]] std::filesystem::path thumbnailPathFromRef(const std::string& thumbnailRef) const;
    [[nodiscard]] std::filesystem::path thumbnailDirectory() const { return thumbnailDir_; }

    [[nodiscard]] core::Result<domain::LibraryEntry> registerFile(
        const std::filesystem::path& filePath,
        const std::string& title = {},
        int pageCount = 0,
        bool markOpened = false);

    /// Registers a document whose metadata was already read by the engine.
    [[nodiscard]] core::Result<domain::LibraryEntry> registerDocument(
        const std::filesystem::path& filePath,
        const domain::DocumentMetadata& metadata,
        bool markOpened,
        const std::shared_ptr<engine::IPdfDocument>& document = nullptr);

    // Registered folders (persisted in SQLite; mirrored to QSettings for
    // backwards compatibility with earlier milestones).
    [[nodiscard]] core::VoidResult registerFolder(const std::string& folder, bool scan = true);
    [[nodiscard]] core::VoidResult unregisterFolder(const std::string& folder);
    [[nodiscard]] core::Result<std::vector<std::string>> indexedFolders() const;

    /// Scans folders recursively in a background thread. `knownEntries` is a
    /// snapshot used to skip unchanged files and detect renames. `cancel` may
    /// be null.
    [[nodiscard]] QFuture<ScanResult> scanFoldersAsync(
        const std::vector<std::string>& folders,
        const std::vector<domain::LibraryEntry>& knownEntries = {},
        std::shared_ptr<std::atomic_bool> cancel = nullptr);

    /// Applies a scan result: upserts discovered entries and prunes entries
    /// whose files disappeared from successfully scanned folders. Must be
    /// called on the thread that owns the repository. Returns upserted count.
    int synchronizeScanResult(const ScanResult& result);

    /// Backwards-compatible helper that only upserts.
    int commitScannedEntries(const std::vector<domain::LibraryEntry>& entries);

    void refreshAvailability();

    [[nodiscard]] core::Result<std::vector<domain::LibraryEntry>> allEntries() const;
    [[nodiscard]] core::Result<std::vector<domain::LibraryEntry>> recentDocuments(int limit = 15) const;
    [[nodiscard]] core::Result<std::vector<domain::LibraryEntry>> pinnedDocuments() const;
    [[nodiscard]] core::Result<std::optional<domain::LibraryEntry>> entryForId(const std::string& documentId) const;

    [[nodiscard]] core::VoidResult setPinned(const std::string& documentId, bool pinned);
    [[nodiscard]] core::VoidResult setLastReadPage(const std::string& documentId, int pageIndex);

    /// Removes only application state. The PDF file is never touched.
    [[nodiscard]] core::VoidResult removeDocument(const std::string& documentId);

signals:
    void scanProgress(int discoveredCount, const QString& currentPath);
    void thumbnailReady(const QString& documentId);

private:
    [[nodiscard]] domain::LibraryEntry inspectDocument(
        const std::filesystem::path& filePath,
        const std::string& folderRoot,
        const std::string& documentId,
        const domain::LibraryEntry* previous,
        int& errorCount);

    [[nodiscard]] std::string resolveIdentityForImport(
        const std::filesystem::path& filePath,
        const std::string& computedId) const;

    [[nodiscard]] bool generateThumbnail(
        const std::filesystem::path& filePath,
        const std::string& documentId,
        const std::shared_ptr<engine::IPdfDocument>& document) const;

    std::shared_ptr<infrastructure::SqliteWorkspaceRepository> repo_;
    std::shared_ptr<infrastructure::SettingsService> settings_;
    std::shared_ptr<engine::IPdfEngine> engine_;
    std::filesystem::path thumbnailDir_;
};

} // namespace openpdf::workspace
