#include "home/HomeScreen.hpp"
#include "mainwindow/MainWindow.hpp"
#include "openpdf/application/DocumentService.hpp"
#include "openpdf/engine/pdfium/PdfiumEngine.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include "openpdf/platform/PlatformServices.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "openpdf/workspace/LibraryService.hpp"
#include "themes/ThemeManager.hpp"
#include <QDir>
#include <QSettings>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest/QtTest>

using namespace openpdf;

class TestUiFlows : public QObject {
    Q_OBJECT
private slots:
    void testLaunchAndThemeSwitch() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto dbPath = std::filesystem::path((dir.path() + "/ui_test.db").toStdU16String());

        auto repo = std::make_shared<infrastructure::SqliteWorkspaceRepository>(dbPath);
        QVERIFY(repo->initialize().has_value());

        auto settings = std::make_shared<infrastructure::SettingsService>(
            QStringLiteral("OpenPDFSuiteTests"),
            QStringLiteral("ui-") + QUuid::createUuid().toString(QUuid::WithoutBraces));
        settings->setIndexedFolders({});
        settings->setLibraryViewMode(domain::LibraryViewMode::Grid);

        auto library = std::make_shared<workspace::LibraryService>(
            repo,
            settings,
            nullptr,
            std::filesystem::path((dir.path() + "/thumbs").toStdU16String()));
        auto engine = std::make_shared<engine::pdfium::PdfiumEngine>();
        auto docService = std::make_shared<application::DocumentService>(engine, library, repo);
        auto cache = std::make_shared<rendering::RenderCache>(16 * 1024 * 1024);
        auto scheduler = std::make_shared<rendering::RenderScheduler>(cache, 1);
        auto platform = platform::PlatformServices::createDefault();
        ui::ThemeManager themeManager;

        ui::MainWindow win(docService, library, settings, cache, scheduler, &themeManager, platform);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));

        auto* home = win.findChild<ui::HomeScreen*>(QStringLiteral("HomeScreen"));
        QVERIFY(home != nullptr);
        QCOMPARE(home->currentState(), ui::HomeScreen::State::Empty);

        domain::LibraryEntry entry;
        entry.documentId = "ui-doc";
        entry.filePath = (dir.path() + "/ui-doc.pdf").toStdString();
        entry.fileName = "ui-doc.pdf";
        entry.title = "UI Document";
        entry.pageCount = 4;
        entry.addedAtEpochMs = 1000;
        entry.lastModifiedEpochMs = 1000;
        QVERIFY(repo->upsertLibraryEntry(entry).has_value());

        home->refresh();
        QCOMPARE(home->currentState(), ui::HomeScreen::State::Library);

        themeManager.setTheme(core::ThemeMode::Light);
        QCOMPARE(themeManager.currentTheme(), core::ThemeMode::Light);

        themeManager.setTheme(core::ThemeMode::Dark);
        QCOMPARE(themeManager.currentTheme(), core::ThemeMode::Dark);
    }

    void testLibraryPreferencesPersist() {
        const QString app = QStringLiteral("prefs-") +
                            QUuid::createUuid().toString(QUuid::WithoutBraces);
        {
            infrastructure::SettingsService settings(QStringLiteral("OpenPDFSuiteTests"), app);
            settings.setLibraryViewMode(domain::LibraryViewMode::List);
            settings.setLibrarySortCriteria(domain::LibrarySortCriteria::FileSize);
            settings.setLibrarySortAscending(true);
        }
        {
            infrastructure::SettingsService settings(QStringLiteral("OpenPDFSuiteTests"), app);
            QCOMPARE(settings.libraryViewMode(), domain::LibraryViewMode::List);
            QCOMPARE(settings.librarySortCriteria(), domain::LibrarySortCriteria::FileSize);
            QVERIFY(settings.librarySortAscending());
        }
        QSettings cleanup(QStringLiteral("OpenPDFSuiteTests"), app);
        cleanup.clear();
    }
};

QTEST_MAIN(TestUiFlows)
#include "test_ui_flows.moc"
