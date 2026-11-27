#include "mainwindow/MainWindow.hpp"
#include "openpdf/application/DocumentService.hpp"
#include "openpdf/engine/pdfium/PdfiumEngine.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "openpdf/workspace/LibraryService.hpp"
#include "themes/ThemeManager.hpp"
#include <QApplication>
#include <QDir>
#include <QStandardPaths>
#include <memory>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("OpenPDF Suite");
    app.setOrganizationName("OpenPDFSuite");
    app.setApplicationVersion("0.1.0");

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dataDir);
    const auto dbPath = std::filesystem::path((dataDir + "/workspace.db").toStdString());

    auto repo = std::make_shared<openpdf::infrastructure::SqliteWorkspaceRepository>(dbPath);
    (void)repo->initialize();

    auto settings = std::make_shared<openpdf::infrastructure::SettingsService>();
    auto engine = std::make_shared<openpdf::engine::pdfium::PdfiumEngine>();
    const auto thumbDir = std::filesystem::path((dataDir + "/thumbnails").toStdString());
    auto library = std::make_shared<openpdf::workspace::LibraryService>(repo, settings, engine, thumbDir);
    auto docService = std::make_shared<openpdf::application::DocumentService>(engine, library, repo);

    auto renderCache = std::make_shared<openpdf::rendering::RenderCache>(256 * 1024 * 1024);
    auto renderScheduler = std::make_shared<openpdf::rendering::RenderScheduler>(renderCache, 2);
    auto themeManager = new openpdf::ui::ThemeManager(&app);

    openpdf::ui::MainWindow window(
        docService,
        library,
        settings,
        renderCache,
        renderScheduler,
        themeManager);
    window.show();

    if (argc > 1) {
        window.openFile(QString::fromLocal8Bit(argv[1]));
    }

    return app.exec();
}
