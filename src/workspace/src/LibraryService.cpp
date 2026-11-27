#include "openpdf/workspace/LibraryService.hpp"
#include "openpdf/infrastructure/DocumentIdentity.hpp"
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QImage>
#include <QtConcurrent/QtConcurrent>

namespace openpdf::workspace {

LibraryService::LibraryService(
    std::shared_ptr<infrastructure::SqliteWorkspaceRepository> repo,
    std::shared_ptr<infrastructure::SettingsService> settings,
    std::shared_ptr<engine::IPdfEngine> engine,
    std::filesystem::path thumbnailDir)
    : repo_(std::move(repo))
    , settings_(std::move(settings))
    , engine_(std::move(engine))
    , thumbnailDir_(std::move(thumbnailDir)) {
    if (!thumbnailDir_.empty()) {
        QDir().mkpath(QString::fromStdString(thumbnailDir_.string()));
    }
}

std::filesystem::path LibraryService::thumbnailPathFor(const std::string& documentId) const {
    if (thumbnailDir_.empty() || documentId.empty()) return {};
    return thumbnailDir_ / (documentId + ".png");
}

core::Result<domain::LibraryEntry> LibraryService::registerFile(
    const std::filesystem::path& filePath,
    const std::string& title,
    int pageCount,
    bool markOpened) {
    auto idRes = infrastructure::DocumentIdentity::computeId(filePath);
    if (!idRes.has_value()) {
        return std::unexpected(idRes.error());
    }

    QFileInfo info(QString::fromStdString(filePath.string()));
    const int64_t nowMs = QDateTime::currentMSecsSinceEpoch();

    domain::LibraryEntry entry;
    entry.documentId = *idRes;
    entry.filePath = info.absoluteFilePath().toStdString();
    entry.fileName = info.fileName().toStdString();
    entry.title = title.empty() ? info.completeBaseName().toStdString() : title;
    entry.fileSizeBytes = static_cast<uint64_t>(info.size());
    entry.pageCount = pageCount;
    entry.isAvailable = true;
    entry.addedAtEpochMs = nowMs;
    entry.lastOpenedEpochMs = markOpened ? nowMs : 0;

    auto res = repo_->upsertLibraryEntry(entry);
    if (!res.has_value()) {
        return std::unexpected(res.error());
    }
    return entry;
}

QFuture<std::vector<domain::LibraryEntry>> LibraryService::scanFoldersAsync(const std::vector<std::string>& folders) {
    return QtConcurrent::run([this, folders]() -> std::vector<domain::LibraryEntry> {
        std::vector<domain::LibraryEntry> discovered;
        const int64_t nowMs = QDateTime::currentMSecsSinceEpoch();
        for (const auto& folder : folders) {
            QDirIterator it(
                QString::fromStdString(folder),
                QStringList() << "*.pdf" << "*.PDF",
                QDir::Files,
                QDirIterator::Subdirectories);
            while (it.hasNext()) {
                const QString path = it.next();
                const std::filesystem::path fsPath(path.toStdU16String());
                auto idRes = infrastructure::DocumentIdentity::computeId(fsPath);
                if (!idRes.has_value()) continue;

                std::string title;
                int pageCount = 0;

                if (engine_ && engine_->isAvailable()) {
                    if (auto docRes = engine_->openDocument(fsPath); docRes.has_value()) {
                        const auto meta = (*docRes)->metadata();
                        title = meta.title;
                        pageCount = (*docRes)->pageCount();

                        if (!thumbnailDir_.empty() && pageCount > 0) {
                            const auto thumbPath = thumbnailPathFor(*idRes);
                            const QFileInfo pdfInfo(path);
                            const QFileInfo thumbInfo(QString::fromStdString(thumbPath.string()));
                            if (!thumbInfo.exists() || thumbInfo.lastModified() < pdfInfo.lastModified()) {
                                if (auto pageRes = (*docRes)->page(0); pageRes.has_value()) {
                                    engine::RenderOptions opts;
                                    opts.scale = 0.25;
                                    opts.dpi = 96.0;
                                    if (auto bmp = (*pageRes)->render(opts); bmp.has_value() && bmp->isValid()) {
                                        QImage img(bmp->pixels.data(), bmp->width, bmp->height, bmp->strideBytes, QImage::Format_ARGB32);
                                        const QString tmpPath = QString::fromStdString(thumbPath.string()) + ".tmp.png";
                                        if (img.save(tmpPath, "PNG")) {
                                            QFile::remove(QString::fromStdString(thumbPath.string()));
                                            QFile::rename(tmpPath, QString::fromStdString(thumbPath.string()));
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                QFileInfo info(path);
                domain::LibraryEntry entry;
                entry.documentId = *idRes;
                entry.filePath = info.absoluteFilePath().toStdString();
                entry.fileName = info.fileName().toStdString();
                entry.title = title.empty() ? info.completeBaseName().toStdString() : title;
                entry.fileSizeBytes = static_cast<uint64_t>(info.size());
                entry.pageCount = pageCount;
                entry.isAvailable = true;
                entry.addedAtEpochMs = nowMs;
                entry.lastOpenedEpochMs = 0;
                discovered.push_back(std::move(entry));
            }
        }
        return discovered;
    });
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

core::VoidResult LibraryService::setPinned(const std::string& documentId, bool pinned) {
    return repo_->setPinned(documentId, pinned);
}

} // namespace openpdf::workspace
