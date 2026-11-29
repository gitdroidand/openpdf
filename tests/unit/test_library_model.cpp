#include "library/LibraryModel.hpp"
#include <QtTest/QtTest>
#include <vector>

using namespace openpdf;

namespace {

domain::LibraryEntry makeEntry(
    const std::string& id,
    const std::string& name,
    int64_t added,
    int64_t modified,
    uint64_t size,
    int pages,
    bool pinned = false) {
    domain::LibraryEntry entry;
    entry.documentId = id;
    entry.fileName = name + ".pdf";
    entry.title = name;
    entry.filePath = "C:/docs/" + name + ".pdf";
    entry.addedAtEpochMs = added;
    entry.lastModifiedEpochMs = modified;
    entry.fileSizeBytes = size;
    entry.pageCount = pages;
    entry.isPinned = pinned;
    return entry;
}

QStringList titles(const ui::LibraryModel& model) {
    QStringList out;
    for (int row = 0; row < model.rowCount(); ++row) {
        out << model.data(model.index(row, 0), ui::LibraryModel::TitleRole).toString();
    }
    return out;
}

} // namespace

class TestLibraryModel : public QObject {
    Q_OBJECT
private slots:
    void testPinnedPriorityAndSortDirection() {
        ui::LibraryModel model;
        model.setEntries({
            makeEntry("a", "Alpha", 100, 300, 3000, 3, false),
            makeEntry("b", "Beta", 200, 200, 1000, 8, true),
            makeEntry("c", "Charlie", 300, 100, 2000, 1, false),
            makeEntry("d", "Delta", 400, 400, 4000, 5, true),
        });

        model.setSort(domain::LibrarySortCriteria::Name, true);
        QCOMPARE(titles(model), QStringList({"Beta", "Delta", "Alpha", "Charlie"}));

        model.setSort(domain::LibrarySortCriteria::Name, false);
        QCOMPARE(titles(model), QStringList({"Delta", "Beta", "Charlie", "Alpha"}));

        model.setSort(domain::LibrarySortCriteria::DateAdded, false);
        QCOMPARE(titles(model), QStringList({"Delta", "Beta", "Charlie", "Alpha"}));

        model.setSort(domain::LibrarySortCriteria::DateAdded, true);
        QCOMPARE(titles(model), QStringList({"Beta", "Delta", "Alpha", "Charlie"}));

        model.setSort(domain::LibrarySortCriteria::PageCount, true);
        QCOMPARE(titles(model), QStringList({"Delta", "Beta", "Charlie", "Alpha"}));

        model.setSort(domain::LibrarySortCriteria::FileSize, false);
        QCOMPARE(titles(model), QStringList({"Delta", "Beta", "Alpha", "Charlie"}));
    }

    void testPinUnpinUpdatesOrderImmediately() {
        ui::LibraryModel model;
        model.setEntries({
            makeEntry("a", "Alpha", 100, 100, 100, 1),
            makeEntry("b", "Beta", 200, 200, 200, 2),
            makeEntry("c", "Charlie", 300, 300, 300, 3),
        });
        model.setSort(domain::LibrarySortCriteria::Name, true);
        QCOMPARE(titles(model), QStringList({"Alpha", "Beta", "Charlie"}));

        model.setPinned("c", true);
        QCOMPARE(titles(model), QStringList({"Charlie", "Alpha", "Beta"}));

        model.setPinned("a", true);
        QCOMPARE(titles(model), QStringList({"Alpha", "Charlie", "Beta"}));

        model.setPinned("a", false);
        QCOMPARE(titles(model), QStringList({"Charlie", "Alpha", "Beta"}));

        model.setPinned("c", false);
        QCOMPARE(titles(model), QStringList({"Alpha", "Beta", "Charlie"}));
    }

    void testRemoveDocumentAndRoleData() {
        ui::LibraryModel model;
        model.setEntries({
            makeEntry("a", "Alpha", 100, 100, 1024, 1),
            makeEntry("b", "Beta", 200, 200, 2048, 2),
        });
        model.setSort(domain::LibrarySortCriteria::Name, true);
        QCOMPARE(model.rowCount(), 2);

        const QModelIndex index = model.index(1, 0);
        QCOMPARE(model.data(index, ui::LibraryModel::DocumentIdRole).toString(), QString("b"));
        QCOMPARE(model.data(index, ui::LibraryModel::PageCountRole).toInt(), 2);
        QCOMPARE(model.data(index, ui::LibraryModel::FileSizeRole).toULongLong(), 2048ull);
        QCOMPARE(model.data(index, ui::LibraryModel::FilePathRole).toString(), QString("C:/docs/Beta.pdf"));

        model.removeDocument("b");
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.data(model.index(0, 0), ui::LibraryModel::DocumentIdRole).toString(), QString("a"));

        model.setThumbnailDirectory("C:/cache");
        const auto* entry = model.entryAt(0);
        QVERIFY(entry);
        QCOMPARE(model.thumbnailPathFor(*entry), QString("C:/cache/a.png"));
    }
};

QTEST_GUILESS_MAIN(TestLibraryModel)
#include "test_library_model.moc"
