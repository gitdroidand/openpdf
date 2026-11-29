#pragma once

#include "openpdf/domain/LibraryEntry.hpp"
#include <QAbstractListModel>
#include <QString>
#include <vector>

namespace openpdf::ui {

/// Sorting-aware model for the Home Screen library. Pinned documents are
/// always grouped above unpinned documents; the active sort criteria applies
/// inside each group.
class LibraryModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        DocumentIdRole = Qt::UserRole + 1,
        FilePathRole,
        FileNameRole,
        TitleRole,
        IsPinnedRole,
        IsAvailableRole,
        PageCountRole,
        FileSizeRole,
        ModifiedRole,
        AddedRole,
        ThumbnailRefRole,
        LastReadPageRole
    };

    explicit LibraryModel(QObject* parent = nullptr);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;

    void setEntries(std::vector<domain::LibraryEntry> entries);
    void setSort(domain::LibrarySortCriteria criteria, bool ascending);
    void setPinned(const QString& documentId, bool pinned);
    void removeDocument(const QString& documentId);

    [[nodiscard]] const domain::LibraryEntry* entryAt(int row) const;
    [[nodiscard]] int rowForDocumentId(const QString& documentId) const;
    [[nodiscard]] const std::vector<domain::LibraryEntry>& entries() const noexcept { return entries_; }

    void setThumbnailDirectory(const QString& directory) { thumbnailDirectory_ = directory; }
    [[nodiscard]] QString thumbnailPathFor(const domain::LibraryEntry& entry) const;

    [[nodiscard]] domain::LibrarySortCriteria sortCriteria() const noexcept { return criteria_; }
    [[nodiscard]] bool ascending() const noexcept { return ascending_; }

private:
    void rebuild();
    [[nodiscard]] int compare(const domain::LibraryEntry& a, const domain::LibraryEntry& b) const;

    std::vector<domain::LibraryEntry> entries_;
    std::vector<domain::LibraryEntry> sorted_;
    domain::LibrarySortCriteria criteria_{domain::LibrarySortCriteria::DateAdded};
    bool ascending_{false};
    QString thumbnailDirectory_;
};

} // namespace openpdf::ui
