#include "mainwindow/MainWindow.hpp"
#include "openpdf/application/DocumentService.hpp"
#include "openpdf/engine/pdfium/PdfiumEngine.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "openpdf/workspace/LibraryService.hpp"
#include "themes/ThemeManager.hpp"
#include <QTemporaryDir>
#include <QtTest/QtTest>

using namespace openpdf;

class TestUiFlows : public QObject {
    Q_OBJECT
private slots:
    void testLaunchAndThemeSwitch() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto dbPath = std::filesystem::path((dir.path() + "/ui_test.db").toStdString());

        auto repo = std::make_shared<infrastructure::SqliteWorkspaceRepository>(dbPath);
        QVERIFY(repo->initialize().has_value());

        auto settings = std::make_shared<infrastructure::SettingsService>();
        auto library = std::make_shared<workspace::LibraryService>(repo, settings);
        auto engine = std::make_shared<engine::pdfium::PdfiumEngine>();
        auto docService = std::make_shared<application::DocumentService>(engine, library, repo);
        auto cache = std::make_shared<rendering::RenderCache>(16 * 1024 * 1024);
        auto scheduler = std::make_shared<rendering::RenderScheduler>(cache, 1);
        ui::ThemeManager themeManager;

        ui::MainWindow win(docService, library, settings, cache, scheduler, &themeManager);
        win.show();
        QVERIFY(QTest::qWaitForWindowExposed(&win));

        themeManager.setTheme(core::ThemeMode::Light);
        QCOMPARE(themeManager.currentTheme(), core::ThemeMode::Light);

        themeManager.setTheme(core::ThemeMode::Dark);
        QCOMPARE(themeManager.currentTheme(), core::ThemeMode::Dark);
    }
};

QTEST_MAIN(TestUiFlows)
#include "test_ui_flows.moc"
