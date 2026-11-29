#include "openpdf/engine/pdfium/PdfiumEngine.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include "openpdf/workspace/LibraryService.hpp"
#include <QDir>
#include <QFile>
#include <QPainter>
#include <QPdfWriter>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest/QtTest>
#include <atomic>
#include <memory>

using namespace openpdf;

namespace {

QString makePdf(
    const QString& path,
    int pages,
    const QString& title,
    const QString& author = QString()) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    if (!title.isEmpty()) writer.setTitle(title);
    if (!author.isEmpty()) writer.setAuthor(author);
    QPainter painter(&writer);
    painter.setFont(QFont("Arial", 20));
    for (int page = 0; page < pages; ++page) {
        if (page > 0) writer.newPage();
        painter.drawText(80, 100, QStringLiteral("%1 page %2").arg(title).arg(page + 1));
    }
    painter.end();
    return path;
}

std::shared_ptr<infrastructure::SettingsService> makeTempSettings(const QString& tag) {
    // Each call gets an isolated QSettings identity so the one-time legacy
    // folder migration cannot leak registered folders between test runs.
    static int counter = 0;
    return std::make_shared<infrastructure::SettingsService>(
        QStringLiteral("OpenPDFSuiteTests"),
        QStringLiteral("milestone007-") + tag + QString::number(++counter) +
            QUuid::createUuid().toString(QUuid::WithoutBraces));
}

void waitFor(QFuture<workspace::ScanResult>& future) {
    future.waitForFinished();
}

} // namespace

class TestLibraryMilestone : public QObject {
    Q_OBJECT
private slots:
    void testSchemaMigrationPreservesData() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString dbPath = dir.path() + "/migration.db";

        const QString connection = QUuid::createUuid().toString(QUuid::WithoutBraces);
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connection);
            db.setDatabaseName(dbPath);
            QVERIFY(db.open());
            QSqlQuery q(db);
            QVERIFY(q.exec(R"(CREATE TABLE library_entries (
                document_id TEXT PRIMARY KEY,
                file_path TEXT NOT NULL,
                file_name TEXT NOT NULL,
                title TEXT NOT NULL DEFAULT '',
                file_size_bytes INTEGER NOT NULL DEFAULT 0,
                page_count INTEGER NOT NULL DEFAULT 0,
                is_pinned INTEGER NOT NULL DEFAULT 0,
                is_available INTEGER NOT NULL DEFAULT 1,
                last_opened_ms INTEGER NOT NULL DEFAULT 0,
                added_at_ms INTEGER NOT NULL DEFAULT 0
            ))"));
            QVERIFY(q.exec(
                "INSERT INTO library_entries (document_id, file_path, file_name, title, page_count) "
                "VALUES ('legacy-id', 'C:/legacy.pdf', 'legacy.pdf', 'Legacy Document', 9)"));
        }
        QSqlDatabase::removeDatabase(connection);

        infrastructure::SqliteWorkspaceRepository repo(
            std::filesystem::path(dbPath.toStdU16String()));
        const auto init = repo.initialize();
        QVERIFY2(init.has_value(), init.has_value() ? "" : init.error().message.c_str());

        auto entries = repo.allLibraryEntries();
        QVERIFY(entries.has_value());
        QCOMPARE(entries->size(), std::size_t(1));
        QCOMPARE(entries->front().documentId, std::string("legacy-id"));
        QCOMPARE(entries->front().title, std::string("Legacy Document"));
        QCOMPARE(entries->front().pageCount, 9);
        QVERIFY(entries->front().author.empty());
        QVERIFY(entries->front().thumbnailRef.empty());

        QVERIFY(repo.setPinned("legacy-id", true).has_value());
        auto reloaded = repo.libraryEntry("legacy-id");
        QVERIFY(reloaded.has_value() && reloaded->has_value());
        QVERIFY((*reloaded)->isPinned);
    }

    void testFolderRegistrationAndRemovalPolicy() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString dbPath = dir.path() + "/folders.db";
        const QString pdfRoot = dir.path() + "/root";
        QVERIFY(QDir().mkpath(pdfRoot));
        const QString pdfPath = makePdf(pdfRoot + "/doc.pdf", 1, "Doc");

        auto repo = std::make_shared<infrastructure::SqliteWorkspaceRepository>(
            std::filesystem::path(dbPath.toStdU16String()));
        QVERIFY(repo->initialize().has_value());
        auto settings = makeTempSettings("folders");
        auto engine = std::make_shared<engine::pdfium::PdfiumEngine>();
        workspace::LibraryService lib(repo, settings, engine, dir.path().toStdString() + "/thumbs");

        QVERIFY(lib.registerFolder(pdfRoot.toStdString()).has_value());
        QVERIFY(lib.registerFolder(pdfRoot.toStdString()).has_value());
        auto folders = lib.indexedFolders();
        QVERIFY(folders.has_value());
        QCOMPARE(folders->size(), std::size_t(1));

        auto future = lib.scanFoldersAsync(*folders);
        waitFor(future);
        QCOMPARE(lib.synchronizeScanResult(future.result()), 1);
        QCOMPARE(lib.allEntries()->size(), std::size_t(1));

        QVERIFY(lib.unregisterFolder(pdfRoot.toStdString()).has_value());
        QCOMPARE(lib.indexedFolders()->size(), std::size_t(0));
        auto entries = lib.allEntries();
        QVERIFY(entries.has_value());
        QCOMPARE(entries->size(), std::size_t(1));
        QVERIFY(entries->front().folderRoot.empty());
        QVERIFY(QFileInfo::exists(pdfPath));

        // Persistence across service/repository instances.
        QVERIFY(lib.registerFolder(pdfRoot.toStdString()).has_value());
        auto repo2 = std::make_shared<infrastructure::SqliteWorkspaceRepository>(
            std::filesystem::path(dbPath.toStdU16String()));
        QVERIFY(repo2->initialize().has_value());
        auto settings2 = makeTempSettings("folders-2");
        workspace::LibraryService lib2(repo2, settings2);
        auto folders2 = lib2.indexedFolders();
        QVERIFY(folders2.has_value());
        QCOMPARE(folders2->size(), std::size_t(1));
        QCOMPARE(folders2->front(), QString::fromStdString(pdfRoot.toStdString()).toStdString());
    }

    void testRecursiveScanMetadataAndDuplicatePrevention() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.path() + "/library";
        const QString nested = root + "/nested";
        QVERIFY(QDir().mkpath(nested));
        makePdf(root + "/a.pdf", 3, "Alpha", "Author A");
        makePdf(nested + "/b.pdf", 1, "Beta", "Author B");
        {
            QFile txt(nested + "/notes.txt");
            QVERIFY(txt.open(QIODevice::WriteOnly));
            txt.write("not a pdf");
        }

        auto repo = std::make_shared<infrastructure::SqliteWorkspaceRepository>(
            std::filesystem::path((dir.path() + "/scan.db").toStdU16String()));
        QVERIFY(repo->initialize().has_value());
        auto settings = makeTempSettings("scan");
        auto engine = std::make_shared<engine::pdfium::PdfiumEngine>();
        const auto thumbDir = std::filesystem::path((dir.path() + "/thumbs").toStdU16String());
        workspace::LibraryService lib(repo, settings, engine, thumbDir);

        auto future = lib.scanFoldersAsync({root.toStdString()});
        waitFor(future);
        auto result = future.result();
        QCOMPARE(result.discoveredCount, 2);
        QCOMPARE(result.entries.size(), std::size_t(2));
        QCOMPARE(result.scannedFolders.size(), std::size_t(1));
        QVERIFY(result.unavailableFolders.empty());
        QCOMPARE(result.errorCount, 0);

        QCOMPARE(lib.synchronizeScanResult(result), 2);
        auto entries = lib.allEntries();
        QVERIFY(entries.has_value());
        QCOMPARE(entries->size(), std::size_t(2));

        const domain::LibraryEntry* alpha = nullptr;
        const domain::LibraryEntry* beta = nullptr;
        for (const auto& entry : *entries) {
            if (entry.fileName == "a.pdf") alpha = &entry;
            if (entry.fileName == "b.pdf") beta = &entry;
        }
        QVERIFY(alpha && beta);
        QCOMPARE(alpha->pageCount, 3);
        QCOMPARE(alpha->title, std::string("Alpha"));
        QCOMPARE(alpha->author, std::string("Author A"));
        QVERIFY(alpha->lastModifiedEpochMs > 0);
        QVERIFY(alpha->lastIndexedEpochMs > 0);
        QVERIFY(!alpha->thumbnailRef.empty());
        QVERIFY(QFileInfo::exists(QString::fromStdU16String(
            lib.thumbnailPathFor(alpha->documentId).u16string())));

        const int64_t added = alpha->addedAtEpochMs;
        auto future2 = lib.scanFoldersAsync({root.toStdString()}, *entries);
        waitFor(future2);
        QCOMPARE(lib.synchronizeScanResult(future2.result()), 2);
        auto entries2 = lib.allEntries();
        QCOMPARE(entries2->size(), std::size_t(2));
        for (const auto& entry : *entries2) {
            if (entry.fileName == "a.pdf") {
                QCOMPARE(entry.addedAtEpochMs, added);
            }
        }
    }

    void testMissingFolderCorruptPdfAndCancellation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.path() + "/root";
        QVERIFY(QDir().mkpath(root));
        {
            QFile broken(root + "/broken.pdf");
            QVERIFY(broken.open(QIODevice::WriteOnly));
            broken.write("NOT A PDF");
        }
        const QString missing = dir.path() + "/does-not-exist";

        auto repo = std::make_shared<infrastructure::SqliteWorkspaceRepository>(
            std::filesystem::path((dir.path() + "/errors.db").toStdU16String()));
        QVERIFY(repo->initialize().has_value());
        auto settings = makeTempSettings("errors");
        auto engine = std::make_shared<engine::pdfium::PdfiumEngine>();
        workspace::LibraryService lib(repo, settings, engine, dir.path().toStdString() + "/thumbs");

        auto future = lib.scanFoldersAsync({root.toStdString(), missing.toStdString()});
        waitFor(future);
        auto result = future.result();
        QCOMPARE(result.unavailableFolders.size(), std::size_t(1));
        QCOMPARE(result.entries.size(), std::size_t(1));
        QVERIFY(result.errorCount >= 1);
        QCOMPARE(lib.synchronizeScanResult(result), 1);

        // Cancellation before the scan starts.
        auto cancel = std::make_shared<std::atomic_bool>(true);
        auto cancelled = lib.scanFoldersAsync({root.toStdString()}, *lib.allEntries(), cancel);
        waitFor(cancelled);
        QVERIFY(cancelled.result().cancelled);
        QCOMPARE(cancelled.result().discoveredCount, 0);

        // Existing entries survive a cancelled scan.
        QCOMPARE(lib.allEntries()->size(), std::size_t(1));
    }

    void testDeletedAndRenamedFilesReconcile() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.path() + "/root";
        QVERIFY(QDir().mkpath(root));
        const QString keep = makePdf(root + "/keep.pdf", 2, "Keep");
        const QString rename = makePdf(root + "/rename.pdf", 5, "Rename");

        auto repo = std::make_shared<infrastructure::SqliteWorkspaceRepository>(
            std::filesystem::path((dir.path() + "/reconcile.db").toStdU16String()));
        QVERIFY(repo->initialize().has_value());
        auto settings = makeTempSettings("reconcile");
        auto engine = std::make_shared<engine::pdfium::PdfiumEngine>();
        workspace::LibraryService lib(repo, settings, engine, dir.path().toStdString() + "/thumbs");

        auto first = lib.scanFoldersAsync({root.toStdString()});
        waitFor(first);
        QCOMPARE(lib.synchronizeScanResult(first.result()), 2);

        auto firstEntries = lib.allEntries();
        QVERIFY(firstEntries.has_value());
        QString renameId;
        QStringList scannedNames;
        for (const auto& entry : *firstEntries) {
            scannedNames << QString::fromStdString(entry.fileName);
            if (entry.fileName == "rename.pdf") renameId = QString::fromStdString(entry.documentId);
        }
        QVERIFY2(!renameId.isEmpty(), qPrintable(scannedNames.join(QStringLiteral(", "))));

        const QString renamedPath = root + "/renamed.pdf";
        QVERIFY(QFile::rename(rename, renamedPath));
        QVERIFY(QFile::remove(keep));

        auto knownResult = lib.allEntries();
        QVERIFY(knownResult.has_value());
        auto known = *knownResult;
        auto second = lib.scanFoldersAsync({root.toStdString()}, known);
        waitFor(second);
        (void)lib.synchronizeScanResult(second.result());

        auto entries = lib.allEntries();
        QVERIFY(entries.has_value());
        QCOMPARE(entries->size(), std::size_t(1));
        QCOMPARE(QString::fromStdString(entries->front().documentId), renameId);
        QCOMPARE(entries->front().fileName, std::string("renamed.pdf"));
    }

    void testThumbnailCacheReuseAndInvalidation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.path() + "/root";
        QVERIFY(QDir().mkpath(root));
        const QString pdfPath = makePdf(root + "/thumb.pdf", 1, "Thumb");

        auto repo = std::make_shared<infrastructure::SqliteWorkspaceRepository>(
            std::filesystem::path((dir.path() + "/thumb.db").toStdU16String()));
        QVERIFY(repo->initialize().has_value());
        auto settings = makeTempSettings("thumb");
        auto engine = std::make_shared<engine::pdfium::PdfiumEngine>();
        workspace::LibraryService lib(repo, settings, engine, dir.path().toStdString() + "/thumbs");

        auto first = lib.scanFoldersAsync({root.toStdString()});
        waitFor(first);
        (void)lib.synchronizeScanResult(first.result());
        auto entries = lib.allEntries();
        QVERIFY(entries.has_value());
        const QString thumbPath = QString::fromStdString(
            lib.thumbnailPathFor(entries->front().documentId).string());
        QVERIFY(QFileInfo::exists(thumbPath));

        // Reuse: unchanged rescan must keep the existing file untouched.
        const QDateTime firstModified = QFileInfo(thumbPath).lastModified();
        QTest::qWait(20);
        auto second = lib.scanFoldersAsync({root.toStdString()}, *entries);
        waitFor(second);
        QCOMPARE(QFileInfo(thumbPath).lastModified(), firstModified);

        // Missing cache file is regenerated.
        QVERIFY(QFile::remove(thumbPath));
        auto third = lib.scanFoldersAsync({root.toStdString()}, *entries);
        waitFor(third);
        QVERIFY(QFileInfo::exists(thumbPath));

        // Modified source invalidates and regenerates.
        QTest::qWait(20);
        makePdf(pdfPath, 4, "Thumb Updated");
        auto fourth = lib.scanFoldersAsync({root.toStdString()}, *entries);
        waitFor(fourth);
        (void)lib.synchronizeScanResult(fourth.result());
        QVERIFY(QFileInfo::exists(thumbPath));
        auto updated = lib.allEntries();
        QCOMPARE(updated->front().pageCount, 4);
    }

    void testPinPersistenceAndLastReadPage() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.path() + "/root";
        QVERIFY(QDir().mkpath(root));
        makePdf(root + "/pin.pdf", 2, "Pin Me");

        const auto dbPath = std::filesystem::path((dir.path() + "/pin.db").toStdU16String());
        QString documentId;
        {
            auto repo = std::make_shared<infrastructure::SqliteWorkspaceRepository>(dbPath);
            QVERIFY(repo->initialize().has_value());
            auto settings = makeTempSettings("pin");
            auto engine = std::make_shared<engine::pdfium::PdfiumEngine>();
            workspace::LibraryService lib(repo, settings, engine, dir.path().toStdString() + "/thumbs");
            auto future = lib.scanFoldersAsync({root.toStdString()});
            waitFor(future);
            (void)lib.synchronizeScanResult(future.result());
            auto entries = lib.allEntries();
            QVERIFY(entries.has_value() && !entries->empty());
            documentId = QString::fromStdString(entries->front().documentId);
            QVERIFY(lib.setPinned(documentId.toStdString(), true).has_value());
            QVERIFY(lib.setLastReadPage(documentId.toStdString(), 1).has_value());
        }

        auto repo2 = std::make_shared<infrastructure::SqliteWorkspaceRepository>(dbPath);
        QVERIFY(repo2->initialize().has_value());
        auto entry = repo2->libraryEntry(documentId.toStdString());
        QVERIFY(entry.has_value() && entry->has_value());
        QVERIFY((*entry)->isPinned);
        QCOMPARE((*entry)->lastReadPage, 1);
    }
};

QTEST_MAIN(TestLibraryMilestone)
#include "test_library_milestone.moc"
