#include "openpdf/engine/pdfium/PdfiumEngine.hpp"
#include "openpdf/infrastructure/DocumentIdentity.hpp"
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
#include <QtTest/QtTest>

using namespace openpdf;

class TestWorkspaceEngine : public QObject {
    Q_OBJECT
private slots:
    void testPdfiumOpenAndRenderRealPdf() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString pdfPath = dir.path() + "/real_test.pdf";

        // Generate a real 2-page PDF using Qt's QPdfWriter
        {
            QPdfWriter writer(pdfPath);
            writer.setPageSize(QPageSize(QPageSize::A4));
            QPainter painter(&writer);
            painter.setFont(QFont("Arial", 24));
            painter.drawText(100, 100, "OpenPDF Suite Page 1");
            writer.newPage();
            painter.drawText(100, 100, "OpenPDF Suite Page 2");
            painter.end();
        }

        engine::pdfium::PdfiumEngine engine;
        QVERIFY(engine.isAvailable());
        QCOMPARE(engine.engineName(), std::string("PDFium"));

        auto docRes = engine.openDocument(std::filesystem::path(pdfPath.toStdString()));
        QVERIFY(docRes.has_value());
        auto doc = *docRes;
        QCOMPARE(doc->pageCount(), 2);

        auto pageRes = doc->page(0);
        QVERIFY(pageRes.has_value());
        auto bmpRes = (*pageRes)->render(engine::RenderOptions{});
        QVERIFY(bmpRes.has_value());
        QVERIFY(bmpRes->isValid());
        QVERIFY(bmpRes->width > 0 && bmpRes->height > 0);
    }

    void testPdfiumInvalidAndEmptyFiles() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString emptyPath = dir.path() + "/empty.pdf";
        {
            QFile f(emptyPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
        }

        const QString invalidPath = dir.path() + "/invalid.pdf";
        {
            QFile f(invalidPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("NOT A PDF FILE");
        }

        engine::pdfium::PdfiumEngine engine;
        auto emptyRes = engine.openDocument(std::filesystem::path(emptyPath.toStdString()));
        QVERIFY(!emptyRes.has_value());
        QCOMPARE(emptyRes.error().code, core::ErrorCode::InvalidPdf);

        auto invalidRes = engine.openDocument(std::filesystem::path(invalidPath.toStdString()));
        QVERIFY(!invalidRes.has_value());
        QCOMPARE(invalidRes.error().code, core::ErrorCode::InvalidPdf);
    }

    void testSqlitePersistence() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto dbPath = std::filesystem::path((dir.path() + "/test.db").toStdString());

        infrastructure::SqliteWorkspaceRepository repo(dbPath);
        QVERIFY(repo.initialize().has_value());

        domain::LibraryEntry entry;
        entry.documentId = "doc-abc";
        entry.filePath = "C:/docs/sample.pdf";
        entry.fileName = "sample.pdf";
        entry.title = "Sample PDF";
        entry.pageCount = 12;
        entry.lastOpenedEpochMs = 1000;
        QVERIFY(repo.upsertLibraryEntry(entry).has_value());

        auto recent = repo.recentDocuments(10);
        QVERIFY(recent.has_value());
        QCOMPARE(recent->size(), std::size_t(1));
        QCOMPARE(recent->front().title, std::string("Sample PDF"));

        domain::ReadingPosition pos;
        pos.documentId = "doc-abc";
        pos.pageIndex = 5;
        pos.scrollOffsetY = 1234.5;
        pos.zoomFactor = 1.25;
        pos.zoomMode = core::ZoomMode::Custom;
        pos.viewMode = core::ViewMode::TwoPage;
        pos.rotation = core::Rotation::Deg90;
        pos.background = core::ReadingBackground::Sepia;
        QVERIFY(repo.saveReadingPosition(pos).has_value());

        auto loaded = repo.loadReadingPosition("doc-abc");
        QVERIFY(loaded.has_value());
        QVERIFY(loaded->has_value());
        QCOMPARE((*loaded)->pageIndex, 5);
        QCOMPARE((*loaded)->scrollOffsetY, 1234.5);
        QCOMPARE((*loaded)->zoomFactor, 1.25);
        QCOMPARE((*loaded)->zoomMode, core::ZoomMode::Custom);
        QCOMPARE((*loaded)->viewMode, core::ViewMode::TwoPage);
        QCOMPARE((*loaded)->rotation, core::Rotation::Deg90);
        QCOMPARE((*loaded)->background, core::ReadingBackground::Sepia);
    }

    void testLegacyReadingPositionSchemaMigration() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto dbPath = std::filesystem::path((dir.path() + "/legacy.db").toStdString());

        // Simulate a database created before the background column existed.
        {
            QSqlDatabase legacy = QSqlDatabase::addDatabase("QSQLITE", "legacy-reader-test");
            legacy.setDatabaseName(QString::fromStdString(dbPath.string()));
            QVERIFY(legacy.open());
            QSqlQuery query(legacy);
            QVERIFY(query.exec(
                "CREATE TABLE reading_positions ("
                "document_id TEXT PRIMARY KEY,"
                "page_index INTEGER NOT NULL DEFAULT 0,"
                "scroll_offset_y REAL NOT NULL DEFAULT 0.0,"
                "zoom_factor REAL NOT NULL DEFAULT 1.0,"
                "zoom_mode INTEGER NOT NULL DEFAULT 1,"
                "view_mode INTEGER NOT NULL DEFAULT 0,"
                "rotation INTEGER NOT NULL DEFAULT 0,"
                "updated_at_ms INTEGER NOT NULL DEFAULT 0)"));
            QVERIFY(query.exec(
                "INSERT INTO reading_positions VALUES ('legacy-doc', 7, 88.0, 1.5, 0, 1, 90, 1)"));
            legacy.close();
        }
        QSqlDatabase::removeDatabase("legacy-reader-test");

        infrastructure::SqliteWorkspaceRepository repo(dbPath);
        QVERIFY(repo.initialize().has_value());

        auto loaded = repo.loadReadingPosition("legacy-doc");
        QVERIFY(loaded.has_value());
        QVERIFY(loaded->has_value());
        QCOMPARE((*loaded)->pageIndex, 7);
        QCOMPARE((*loaded)->scrollOffsetY, 88.0);
        QCOMPARE((*loaded)->rotation, core::Rotation::Deg90);
        QCOMPARE((*loaded)->background, core::ReadingBackground::Light);

        domain::ReadingPosition updated = **loaded;
        updated.background = core::ReadingBackground::Dark;
        QVERIFY(repo.saveReadingPosition(updated).has_value());
        QCOMPARE(repo.loadReadingPosition("legacy-doc")->value().background,
                 core::ReadingBackground::Dark);
    }

    void testLibraryRecursiveScanAndThumbnails() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString subDir = dir.path() + "/nested";
        QVERIFY(QDir().mkpath(subDir));

        const QString pdfPath = subDir + "/doc1.pdf";
        {
            QPdfWriter writer(pdfPath);
            QPainter painter(&writer);
            painter.drawText(100, 100, "Library Scan Test");
            writer.newPage();
            painter.drawText(100, 100, "Page 2");
            painter.end();
        }
        {
            QFile nonPdf(subDir + "/notes.txt");
            QVERIFY(nonPdf.open(QIODevice::WriteOnly));
            nonPdf.write("ignore me");
        }

        const auto dbPath = std::filesystem::path((dir.path() + "/lib.db").toStdString());
        const auto thumbDir = std::filesystem::path((dir.path() + "/thumbs").toStdString());

        auto repo = std::make_shared<infrastructure::SqliteWorkspaceRepository>(dbPath);
        QVERIFY(repo->initialize().has_value());
        auto settings = std::make_shared<infrastructure::SettingsService>();
        auto engine = std::make_shared<engine::pdfium::PdfiumEngine>();
        workspace::LibraryService lib(repo, settings, engine, thumbDir);

        auto future = lib.scanFoldersAsync({dir.path().toStdString()});
        future.waitForFinished();
        QCOMPARE(lib.commitScannedEntries(future.result().entries), 1);

        auto entries = lib.allEntries();
        QVERIFY(entries.has_value());
        QCOMPARE(entries->size(), std::size_t(1));
        QCOMPARE(entries->front().pageCount, 2);

        const auto thumbPath = lib.thumbnailPathFor(entries->front().documentId);
        QVERIFY(std::filesystem::exists(thumbPath));

        // Rescan should not create duplicates
        auto future2 = lib.scanFoldersAsync({dir.path().toStdString()});
        future2.waitForFinished();
        QCOMPARE(lib.commitScannedEntries(future2.result().entries), 1);
        QCOMPARE(lib.allEntries()->size(), std::size_t(1));
    }
};

QTEST_MAIN(TestWorkspaceEngine)
#include "test_workspace_engine.moc"
