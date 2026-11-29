#include "library/LibraryModel.hpp"
#include <QFileInfo>
#include <QString>
#include <algorithm>

namespace openpdf::ui {

LibraryModel::LibraryModel(QObject* parent)
    : QAbstractListModel(parent) {}

int LibraryModel::rowCount(const QModelIndex& parent) const {
    if (parent.isValid()) return 0;
    return static_cast<int>(sorted_.size());
}

QVariant LibraryModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(sorted_.size())) {
        return {};
    }
    const auto& e = sorted_[static_cast<std::size_t>(index.row())];
    switch (role) {
    case Qt::DisplayRole:
    case TitleRole:
        return QString::fromStdString(e.title.empty() ? e.fileName : e.title);
    case Qt::ToolTipRole:
        return QString::fromStdString(e.filePath);
    case DocumentIdRole:
        return QString::fromStdString(e.documentId);
    case FilePathRole:
        return QString::fromStdString(e.filePath);
    case FileNameRole:
        return QString::fromStdString(e.fileName);
    case IsPinnedRole:
        return e.isPinned;
    case IsAvailableRole:
        return e.isAvailable;
    case PageCountRole:
        return e.pageCount;
    case FileSizeRole:
        return QVariant::fromValue<qulonglong>(e.fileSizeBytes);
    case ModifiedRole:
        return QVariant::fromValue<qlonglong>(e.lastModifiedEpochMs);
    case AddedRole:
        return QVariant::fromValue<qlonglong>(e.addedAtEpochMs);
    case ThumbnailRefRole:
        return QString::fromStdString(e.thumbnailRef);
    case LastReadPageRole:
        return e.lastReadPage;
    default:
        return {};
    }
}

Qt::ItemFlags LibraryModel::flags(const QModelIndex& index) const {
    if (!index.isValid()) return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable;
}

void LibraryModel::setEntries(std::vector<domain::LibraryEntry> entries) {
    beginResetModel();
    entries_ = std::move(entries);
    rebuild();
    endResetModel();
}

void LibraryModel::setSort(domain::LibrarySortCriteria criteria, bool ascending) {
    if (criteria_ == criteria && ascending_ == ascending) return;
    beginResetModel();
    criteria_ = criteria;
    ascending_ = ascending;
    rebuild();
    endResetModel();
}

void LibraryModel::setPinned(const QString& documentId, bool pinned) {
    const std::string id = documentId.toStdString();
    bool changed = false;
    for (auto& entry : entries_) {
        if (entry.documentId == id) {
            entry.isPinned = pinned;
            changed = true;
        }
    }
    if (!changed) return;
    beginResetModel();
    rebuild();
    endResetModel();
}

void LibraryModel::removeDocument(const QString& documentId) {
    const std::string id = documentId.toStdString();
    const auto it = std::remove_if(
        entries_.begin(),
        entries_.end(),
        [&](const domain::LibraryEntry& e) { return e.documentId == id; });
    if (it == entries_.end()) return;
    beginResetModel();
    entries_.erase(it, entries_.end());
    rebuild();
    endResetModel();
}

const domain::LibraryEntry* LibraryModel::entryAt(int row) const {
    if (row < 0 || row >= static_cast<int>(sorted_.size())) return nullptr;
    return &sorted_[static_cast<std::size_t>(row)];
}

int LibraryModel::rowForDocumentId(const QString& documentId) const {
    const std::string id = documentId.toStdString();
    for (int i = 0; i < static_cast<int>(sorted_.size()); ++i) {
        if (sorted_[static_cast<std::size_t>(i)].documentId == id) return i;
    }
    return -1;
}

QString LibraryModel::thumbnailPathFor(const domain::LibraryEntry& entry) const {
    if (thumbnailDirectory_.isEmpty()) return {};
    QString ref = QString::fromStdString(entry.thumbnailRef);
    if (ref.isEmpty() && !entry.documentId.empty()) {
        ref = QString::fromStdString(entry.documentId) + QStringLiteral(".png");
    }
    if (ref.isEmpty()) return {};
    return thumbnailDirectory_ + QLatin1Char('/') + ref;
}

int LibraryModel::compare(const domain::LibraryEntry& a, const domain::LibraryEntry& b) const {
    auto nameOf = [](const domain::LibraryEntry& e) {
        return QString::fromStdString(e.title.empty() ? e.fileName : e.title);
    };
    int result = 0;
    switch (criteria_) {
    case domain::LibrarySortCriteria::Name:
        result = QString::localeAwareCompare(nameOf(a), nameOf(b));
        break;
    case domain::LibrarySortCriteria::DateAdded:
        result = a.addedAtEpochMs < b.addedAtEpochMs ? -1 : (a.addedAtEpochMs > b.addedAtEpochMs ? 1 : 0);
        break;
    case domain::LibrarySortCriteria::DateModified:
        result = a.lastModifiedEpochMs < b.lastModifiedEpochMs
                     ? -1
                     : (a.lastModifiedEpochMs > b.lastModifiedEpochMs ? 1 : 0);
        break;
    case domain::LibrarySortCriteria::FileSize:
        result = a.fileSizeBytes < b.fileSizeBytes ? -1 : (a.fileSizeBytes > b.fileSizeBytes ? 1 : 0);
        break;
    case domain::LibrarySortCriteria::PageCount:
        result = a.pageCount < b.pageCount ? -1 : (a.pageCount > b.pageCount ? 1 : 0);
        break;
    }
    if (result == 0) {
        result = QString::localeAwareCompare(nameOf(a), nameOf(b));
    }
    if (result == 0) {
        result = QString::compare(
            QString::fromStdString(a.documentId),
            QString::fromStdString(b.documentId));
    }
    return result;
}

void LibraryModel::rebuild() {
    sorted_ = entries_;
    std::sort(sorted_.begin(), sorted_.end(), [this](const domain::LibraryEntry& a, const domain::LibraryEntry& b) {
        if (a.isPinned != b.isPinned) {
            return a.isPinned; // Pinned priority is independent of sort direction.
        }
        const int cmp = compare(a, b);
        return ascending_ ? cmp < 0 : cmp > 0;
    });
}

} // namespace openpdf::ui
