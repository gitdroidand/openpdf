#include "openpdf/workspace/LibraryService.hpp"
#include "openpdf/infrastructure/DocumentIdentity.hpp"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QMultiHash>
#include <QSet>
#include <QtConcurrent/QtConcurrent>
#include <algorithm>

namespace openpdf::workspace {

namespace {

QString toQString(const std::filesystem::path& path) {
    return QString::fromStdU16String(path.u16string());
}

std::filesystem::path fromQString(const QString& path) {
    return std::filesystem::path(path.toStdU16String());
}

std::string normalizedFolderPath(const std::string& folder) {
    const QFileInfo info(QString::fromStdString(folder));
    return QDir::cleanPath(info.absoluteFilePath()).toStdString();
}

QString renameKey(uint64_t size, int64_t modifiedMs) {
    return QString::number(static_cast<qulonglong>(size)) + QLatin1Char(':') +
           QString::number(modifiedMs);
}

void applyMetadata(domain::LibraryEntry& entry, const domain::DocumentMetadata& meta) {
    if (!meta.title.empty()) entry.title = meta.title;
    if (!meta.author.empty()) entry.author = meta.author;
    if (!meta.subject.empty()) entry.subject = meta.subject;
    if (!meta.creator.empty()) entry.creator = meta.creator;
    if (!meta.producer.empty()) entry.producer = meta.producer;
    if (!meta.creationDate.empty()) entry.creationDate = meta.creationDate;
    if (!meta.modificationDate.empty()) entry.modificationDate = meta.modificationDate;
}

} // namespace

LibraryService::LibraryService(
    std::shared_ptr<infrastructure::SqliteWorkspaceRepository> repo,
    std::shared_ptr<infrastructure::SettingsService> settings,
    std::shared_ptr<engine::IPdfEngine> engine,
    std::filesystem::path thumbnailDir,
    QObject* parent)
    : QObject(parent)
    , repo_(std::move(repo))
    , settings_(std::move(settings))
    , engine_(std::move(engine))
    , thumbnailDir_(std::move(thumbnailDir)) {
    if (!thumbnailDir_.empty()) {
        QDir().mkpath(toQString(thumbnailDir_));
    }

    // One-time migration of folders stored by earlier milestones in QSettings.
    if (repo_ && settings_) {
        auto folders = repo_->indexedFolders();
        if (folders.has_value() && folders->empty()) {
            for (const auto& folder : settings_->indexedFolders()) {
                if (!folder.empty()) {
                    (void)repo_->addIndexedFolder(normalizedFolderPath(folder));
                }
            }
        }
    }
}

std::filesystem::path LibraryService::thumbnailPathFor(const std::string& documentId) const {
    if (thumbnailDir_.empty() || documentId.empty()) return {};
    return thumbnailDir_ / (documentId + ".png");
}

std::filesystem::path LibraryService::thumbnailPathFromRef(const std::string& thumbnailRef) const {
    if (thumbnailDir_.empty() || thumbnailRef.empty()) return {};
    return thumbnailDir_ / thumbnailRef;
}

std::string LibraryService::resolveIdentityForImport(
    const std::filesystem::path& filePath,
    const std::string& computedId) const {
    auto direct = repo_->libraryEntry(computedId);
    if (direct.has_value() && direct->has_value()) {
        return computedId;
    }

    const QFileInfo info(toQString(filePath));
    const auto entries = repo_->allLibraryEntries();
    if (entries.has_value()) {
        for (const auto& candidate : *entries) {
            if (candidate.fileSizeBytes != static_cast<uint64_t>(info.size())) continue;
            if (candidate.lastModifiedEpochMs != info.lastModified().toMSecsSinceEpoch()) continue;
            if (QFileInfo::exists(QString::fromStdString(candidate.filePath))) continue;
            // The old path is gone but size and mtime match: treat as a rename.
            return candidate.documentId;
        }
    }
    return computedId;
}

core::Result<domain::LibraryEntry> LibraryService::registerDocument(
    const std::filesystem::path& filePath,
    const domain::DocumentMetadata& metadata,
    bool markOpened,
    const std::shared_ptr<engine::IPdfDocument>& document) {
    auto idRes = infrastructure::DocumentIdentity::computeId(filePath);
    if (!idRes.has_value()) {
        return std::unexpected(idRes.error());
    }

    const std::string documentId = resolveIdentityForImport(filePath, *idRes);
    const QFileInfo info(toQString(filePath));
    const int64_t nowMs = QDateTime::currentMSecsSinceEpoch();

    auto existing = repo_->libraryEntry(documentId);

    domain::LibraryEntry entry;
    entry.documentId = documentId;
    entry.filePath = info.absoluteFilePath().toStdString();
    entry.fileName = info.fileName().toStdString();
    entry.title = metadata.title.empty() ? info.completeBaseName().toStdString() : metadata.title;
    entry.fileSizeBytes = static_cast<uint64_t>(info.size());
    entry.pageCount = metadata.pageCount;
    entry.isAvailable = true;
    entry.addedAtEpochMs = nowMs;
    entry.lastOpenedEpochMs = markOpened ? nowMs : 0;
    entry.lastModifiedEpochMs = info.lastModified().toMSecsSinceEpoch();
    entry.lastIndexedEpochMs = nowMs;
    if (!thumbnailDir_.empty()) {
        entry.thumbnailRef = documentId + ".png";
    }
    applyMetadata(entry, metadata);

    if (existing.has_value() && existing->has_value()) {
        const auto& prev = **existing;
        entry.addedAtEpochMs = prev.addedAtEpochMs > 0 ? prev.addedAtEpochMs : nowMs;
        entry.isPinned = prev.isPinned;
        entry.lastReadPage = prev.lastReadPage;
        entry.folderRoot = prev.folderRoot;
        entry.lastOpenedEpochMs = std::max(prev.lastOpenedEpochMs, entry.lastOpenedEpochMs);
        if (entry.thumbnailRef.empty()) entry.thumbnailRef = prev.thumbnailRef;
    }

    auto res = repo_->upsertLibraryEntry(entry);
    if (!res.has_value()) {
        return std::unexpected(res.error());
    }

    if (!entry.thumbnailRef.empty()) {
        const QFileInfo thumbInfo(toQString(thumbnailPathFor(documentId)));
        if (!thumbInfo.exists() || thumbInfo.lastModified() < info.lastModified()) {
            if (document) {
                (void)generateThumbnail(filePath, documentId, document);
            } else if (engine_ && engine_->isAvailable()) {
                if (auto docRes = engine_->openDocument(filePath); docRes.has_value()) {
                    (void)generateThumbnail(filePath, documentId, *docRes);
                }
            }
        }
    }
    return entry;
}

core::Result<domain::LibraryEntry> LibraryService::registerFile(
    const std::filesystem::path& filePath,
    const std::string& title,
    int pageCount,
    bool markOpened) {
    domain::DocumentMetadata metadata;
    metadata.title = title;
    metadata.pageCount = pageCount;
    if (engine_ && engine_->isAvailable()) {
        if (auto docRes = engine_->openDocument(filePath); docRes.has_value()) {
            metadata = (*docRes)->metadata();
            if (title.empty()) metadata.title = (*docRes)->metadata().title;
            if (pageCount <= 0) metadata.pageCount = (*docRes)->pageCount();
        }
    }
    return registerDocument(filePath, metadata, markOpened);
}

core::VoidResult LibraryService::registerFolder(const std::string& folder, bool scan) {
    (void)scan;
    const std::string normalized = normalizedFolderPath(folder);
    if (normalized.empty()) {
        return std::unexpected(core::Error::make(core::ErrorCode::InvalidArgument, "Folder path is empty."));
    }
    auto res = repo_->addIndexedFolder(normalized);
    if (!res.has_value()) return res;
    if (settings_) {
        auto folders = repo_->indexedFolders();
        if (folders.has_value()) settings_->setIndexedFolders(*folders);
    }
    return {};
}

core::VoidResult LibraryService::unregisterFolder(const std::string& folder) {
    const std::string normalized = normalizedFolderPath(folder);
    auto res = repo_->removeIndexedFolder(normalized);
    if (!res.has_value()) return res;

    // Policy: documents discovered through a removed folder stay in the
    // Library, but are detached from the folder. User files are never deleted.
    auto entries = repo_->allLibraryEntries();
    if (entries.has_value()) {
        for (const auto& entry : *entries) {
            if (QDir::cleanPath(QString::fromStdString(entry.folderRoot)) ==
                QDir::cleanPath(QString::fromStdString(normalized))) {
                (void)repo_->setFolderRoot(entry.documentId, {});
            }
        }
    }
    if (settings_) {
        auto folders = repo_->indexedFolders();
        if (folders.has_value()) settings_->setIndexedFolders(*folders);
    }
    return {};
}

core::Result<std::vector<std::string>> LibraryService::indexedFolders() const {
    return repo_->indexedFolders();
}

bool LibraryService::generateThumbnail(
    const std::filesystem::path& filePath,
    const std::string& documentId,
    const std::shared_ptr<engine::IPdfDocument>& document) const {
    if (thumbnailDir_.empty() || !document) return false;
    const auto thumbPath = thumbnailPathFor(documentId);
    const QFileInfo pdfInfo(toQString(filePath));
    const QFileInfo thumbInfo(toQString(thumbPath));
    if (thumbInfo.exists() && thumbInfo.lastModified() >= pdfInfo.lastModified()) {
        return true;
    }

    auto pageRes = document->page(0);
    if (!pageRes.has_value()) return false;

    engine::RenderOptions opts;
    const auto size = (*pageRes)->sizePoints();
    const double targetWidth = 360.0;
    opts.scale = size.width > 0.0 ? std::clamp(targetWidth / size.width, 0.15, 2.0) : 0.5;
    opts.dpi = 96.0;
    auto bmp = (*pageRes)->render(opts);
    if (!bmp.has_value() || !bmp->isValid()) return false;

    QImage image(
        bmp->pixels.data(),
        bmp->width,
        bmp->height,
        bmp->strideBytes,
        QImage::Format_ARGB32);
    if (image.isNull()) return false;
    // Detach from the rendered bitmap before it is destroyed.
    image = image.copy();

    const QString finalPath = toQString(thumbPath);
    const QString tempPath = finalPath + QStringLiteral(".tmp.png");
    if (!image.save(tempPath, "PNG")) {
        QFile::remove(tempPath);
        return false;
    }
    QFile::remove(finalPath);
    if (!QFile::rename(tempPath, finalPath)) {
        QFile::remove(tempPath);
        return false;
    }
    return true;
}

domain::LibraryEntry LibraryService::inspectDocument(
    const std::filesystem::path& filePath,
    const std::string& folderRoot,
    const std::string& documentId,
    const domain::LibraryEntry* previous,
    int& errorCount) {
    const QFileInfo info(toQString(filePath));
    const int64_t nowMs = QDateTime::currentMSecsSinceEpoch();

    domain::LibraryEntry entry;
    entry.documentId = documentId;
    entry.filePath = info.absoluteFilePath().toStdString();
    entry.fileName = info.fileName().toStdString();
    entry.title = info.completeBaseName().toStdString();
    entry.fileSizeBytes = static_cast<uint64_t>(info.size());
    entry.isAvailable = true;
    entry.folderRoot = folderRoot;
    entry.lastModifiedEpochMs = info.lastModified().toMSecsSinceEpoch();
    entry.lastIndexedEpochMs = nowMs;
    entry.addedAtEpochMs = previous && previous->addedAtEpochMs > 0 ? previous->addedAtEpochMs : nowMs;
    if (!thumbnailDir_.empty()) entry.thumbnailRef = documentId + ".png";

    if (previous) {
        entry.isPinned = previous->isPinned;
        entry.lastOpenedEpochMs = previous->lastOpenedEpochMs;
        entry.lastReadPage = previous->lastReadPage;
        entry.author = previous->author;
        entry.subject = previous->subject;
        entry.creator = previous->creator;
        entry.producer = previous->producer;
        entry.creationDate = previous->creationDate;
        entry.modificationDate = previous->modificationDate;
        if (entry.thumbnailRef.empty()) entry.thumbnailRef = previous->thumbnailRef;
    }

    if (engine_ && engine_->isAvailable()) {
        auto docRes = engine_->openDocument(filePath);
        if (docRes.has_value()) {
            const auto meta = (*docRes)->metadata();
            applyMetadata(entry, meta);
            entry.pageCount = (*docRes)->pageCount();
            if (generateThumbnail(filePath, documentId, *docRes)) {
                emit thumbnailReady(QString::fromStdString(documentId));
            }
        } else {
            ++errorCount;
            // Keep the entry discoverable; failure is reported when opened.
            if (entry.title.empty()) entry.title = info.completeBaseName().toStdString();
        }
    }
    return entry;
}

QFuture<ScanResult> LibraryService::scanFoldersAsync(
    const std::vector<std::string>& folders,
    const std::vector<domain::LibraryEntry>& knownEntries,
    std::shared_ptr<std::atomic_bool> cancel) {
    return QtConcurrent::run([this, folders, knownEntries, cancel]() -> ScanResult {
        ScanResult result;
        QHash<QString, domain::LibraryEntry> knownById;
        QMultiHash<QString, QString> renameCandidates;
        for (const auto& entry : knownEntries) {
            const QString id = QString::fromStdString(entry.documentId);
            knownById.insert(id, entry);
            if (!QFileInfo::exists(QString::fromStdString(entry.filePath))) {
                renameCandidates.insert(renameKey(entry.fileSizeBytes, entry.lastModifiedEpochMs), id);
            }
        }
        QSet<QString> consumedIds;

        QElapsedTimer progressClock;
        progressClock.start();
        auto report = [&](const QString& path) {
            if (progressClock.elapsed() >= 120) {
                emit scanProgress(result.discoveredCount, path);
                progressClock.restart();
            }
        };

        bool stop = false;
        for (const auto& folder : folders) {
            if (stop) break;
            if (cancel && cancel->load(std::memory_order_relaxed)) {
                result.cancelled = true;
                break;
            }

            const QFileInfo folderInfo(QString::fromStdString(folder));
            if (!folderInfo.exists() || !folderInfo.isDir()) {
                result.unavailableFolders.push_back(folder);
                continue;
            }
            result.scannedFolders.push_back(folder);

            const QString root = QDir::cleanPath(folderInfo.absoluteFilePath());
            QDirIterator it(
                root,
                QStringList{QStringLiteral("*.pdf"), QStringLiteral("*.PDF")},
                QDir::Files | QDir::NoSymLinks,
                QDirIterator::Subdirectories);

            while (it.hasNext()) {
                if (cancel && cancel->load(std::memory_order_relaxed)) {
                    result.cancelled = true;
                    stop = true;
                    break;
                }

                const QString path = it.next();
                const std::filesystem::path fsPath = fromQString(path);
                auto idRes = infrastructure::DocumentIdentity::computeId(fsPath);
                if (!idRes.has_value()) {
                    ++result.errorCount;
                    continue;
                }

                std::string documentId = *idRes;
                const QFileInfo info(path);
                const domain::LibraryEntry* previous = nullptr;
                if (auto found = knownById.constFind(QString::fromStdString(documentId));
                    found != knownById.constEnd()) {
                    previous = &*found;
                } else {
                    const QString key = renameKey(
                        static_cast<uint64_t>(info.size()),
                        info.lastModified().toMSecsSinceEpoch());
                    if (renameCandidates.contains(key)) {
                        const QString oldId = renameCandidates.take(key);
                        if (!consumedIds.contains(oldId)) {
                            consumedIds.insert(oldId);
                            documentId = oldId.toStdString();
                            if (auto foundOld = knownById.constFind(oldId);
                                foundOld != knownById.constEnd()) {
                                previous = &*foundOld;
                            }
                        }
                    }
                }

                const QString thumbPath = toQString(thumbnailPathFor(documentId));
                const QFileInfo thumbInfo(thumbPath);
                const bool unchanged =
                    previous != nullptr &&
                    previous->fileSizeBytes == static_cast<uint64_t>(info.size()) &&
                    previous->lastModifiedEpochMs == info.lastModified().toMSecsSinceEpoch() &&
                    previous->pageCount > 0 &&
                    (thumbnailDir_.empty() ||
                     (thumbInfo.exists() && thumbInfo.lastModified() >= info.lastModified()));

                domain::LibraryEntry entry;
                if (unchanged) {
                    entry = *previous;
                    entry.filePath = info.absoluteFilePath().toStdString();
                    entry.fileName = info.fileName().toStdString();
                    entry.folderRoot = folder;
                    entry.isAvailable = true;
                    entry.lastIndexedEpochMs = QDateTime::currentMSecsSinceEpoch();
                } else {
                    entry = inspectDocument(fsPath, folder, documentId, previous, result.errorCount);
                }

                result.entries.push_back(std::move(entry));
                ++result.discoveredCount;
                report(path);
            }
        }

        emit scanProgress(result.discoveredCount, QString());
        return result;
    });
}

int LibraryService::synchronizeScanResult(const ScanResult& result) {
    QSet<QString> discoveredIds;
    int count = 0;
    for (const auto& entry : result.entries) {
        if (repo_->upsertLibraryEntry(entry).has_value()) {
            ++count;
            discoveredIds.insert(QString::fromStdString(entry.documentId));
        }
    }

    auto all = repo_->allLibraryEntries();
    if (!all.has_value()) return count;

    for (const auto& folder : result.scannedFolders) {
        const QString folderQ = QDir::cleanPath(QString::fromStdString(folder));
        for (const auto& entry : *all) {
            if (QDir::cleanPath(QString::fromStdString(entry.folderRoot)) != folderQ) continue;
            if (discoveredIds.contains(QString::fromStdString(entry.documentId))) continue;
            if (!QFileInfo::exists(QString::fromStdString(entry.filePath))) {
                (void)removeDocument(entry.documentId);
            }
        }
    }

    for (const auto& folder : result.unavailableFolders) {
        const QString folderQ = QDir::cleanPath(QString::fromStdString(folder));
        for (const auto& entry : *all) {
            if (QDir::cleanPath(QString::fromStdString(entry.folderRoot)) == folderQ) {
                (void)repo_->setAvailability(entry.documentId, false);
            }
        }
    }
    return count;
}

int LibraryService::commitScannedEntries(const std::vector<domain::LibraryEntry>& entries) {
    int count = 0;
    for (const auto& e : entries) {
        if (repo_->upsertLibraryEntry(e).has_value()) {
            ++count;
        }
    }
    return count;
}

void LibraryService::refreshAvailability() {
    auto entries = repo_->allLibraryEntries();
    if (!entries.has_value()) return;
    for (const auto& e : *entries) {
        const bool exists = QFileInfo::exists(QString::fromStdString(e.filePath));
        if (exists != e.isAvailable) {
            (void)repo_->setAvailability(e.documentId, exists);
        }
    }
}

core::Result<std::vector<domain::LibraryEntry>> LibraryService::allEntries() const {
    return repo_->allLibraryEntries();
}

core::Result<std::vector<domain::LibraryEntry>> LibraryService::recentDocuments(int limit) const {
    return repo_->recentDocuments(limit);
}

core::Result<std::vector<domain::LibraryEntry>> LibraryService::pinnedDocuments() const {
    return repo_->pinnedDocuments();
}

core::Result<std::optional<domain::LibraryEntry>> LibraryService::entryForId(const std::string& documentId) const {
    return repo_->libraryEntry(documentId);
}

core::VoidResult LibraryService::setPinned(const std::string& documentId, bool pinned) {
    return repo_->setPinned(documentId, pinned);
}

core::VoidResult LibraryService::setLastReadPage(const std::string& documentId, int pageIndex) {
    return repo_->setLastReadPage(documentId, pageIndex);
}

core::VoidResult LibraryService::removeDocument(const std::string& documentId) {
    const auto thumb = thumbnailPathFor(documentId);
    auto res = repo_->removeLibraryEntry(documentId);
    if (!res.has_value()) return res;
    if (!thumb.empty()) {
        QFile::remove(toQString(thumb));
    }
    return {};
}

} // namespace openpdf::workspace
