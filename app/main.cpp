#include "mainwindow/MainWindow.hpp"
#include "openpdf/application/DocumentService.hpp"
#include "openpdf/engine/pdfium/PdfiumEngine.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include "openpdf/platform/CommandLine.hpp"
#include "openpdf/platform/PlatformServices.hpp"
#include "openpdf/platform/SingleInstance.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "openpdf/workspace/LibraryService.hpp"
#include "themes/ThemeManager.hpp"
#include <QApplication>
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <QStringList>
#include <memory>

namespace {

QStringList toQStringList(const std::vector<std::filesystem::path>& paths) {
    QStringList list;
    list.reserve(static_cast<qsizetype>(paths.size()));
    for (const auto& path : paths) {
        list << QString::fromStdU16String(path.u16string());
    }
    return list;
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    // Preserve the previous settings/data namespace so upgrading to the
    // Vellum product name does not orphan an existing PDF library database.
    app.setApplicationName(QStringLiteral("OpenPDF Suite"));
    app.setOrganizationName(QStringLiteral("OpenPDFSuite"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));
    app.setApplicationDisplayName(QStringLiteral("Vellum"));

    const QString dataDir = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(dataDir);
    const auto dbPath = std::filesystem::path((dataDir + QStringLiteral("/workspace.db")).toStdU16String());

    auto repo = std::make_shared<openpdf::infrastructure::SqliteWorkspaceRepository>(dbPath);
    (void)repo->initialize();

    auto settings = std::make_shared<openpdf::infrastructure::SettingsService>();
    auto engine = std::make_shared<openpdf::engine::pdfium::PdfiumEngine>();
    const auto thumbDir = std::filesystem::path((dataDir + QStringLiteral("/thumbnails")).toStdU16String());
    auto library = std::make_shared<openpdf::workspace::LibraryService>(repo, settings, engine, thumbDir);

    auto platform = openpdf::platform::PlatformServices::createDefault();

    // Register the per-user "Open With" entry once. This never changes the
    // user's default PDF handler and does not require administrator rights.
    if (platform.fileAssociation && platform.fileAssociation->isSupported() &&
        !settings->pdfHandlerRegistrationAttempted()) {
        const QString executable = QCoreApplication::applicationFilePath();
        (void)platform.fileAssociation->registerForCurrentUser(
            std::filesystem::path(executable.toStdU16String()));
        settings->setPdfHandlerRegistrationAttempted(true);
    }

    openpdf::platform::SingleInstance singleInstance(QStringLiteral("v1"));
    const QStringList requestedFiles =
        toQStringList(openpdf::platform::extractPdfPaths(QCoreApplication::arguments().mid(1)));

    if (!singleInstance.tryBecomePrimary()) {
        // Another instance owns the library and database. Forward the request
        // and exit without creating a second application window.
        (void)singleInstance.sendOpenRequest(requestedFiles);
        return 0;
    }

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
        themeManager,
        platform);
    window.show();

    QObject::connect(
        &singleInstance,
        &openpdf::platform::SingleInstance::openRequested,
        &window,
        &openpdf::ui::MainWindow::openFiles);

    if (!requestedFiles.isEmpty()) {
        window.openFiles(requestedFiles);
    }

    return app.exec();
}
