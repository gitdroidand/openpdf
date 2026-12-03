#include "openpdf/platform/CommandLine.hpp"
#include "openpdf/platform/PlatformServices.hpp"
#include "openpdf/platform/SingleInstance.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QCoreApplication>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest/QtTest>
#include <filesystem>
#include <memory>
#include <thread>
#if defined(Q_OS_WIN)
#  include <windows.h>
#endif

using namespace openpdf;

class TestPlatform : public QObject {
    Q_OBJECT
private slots:
    void testPdfExtensionDetection() {
        QVERIFY(platform::hasPdfExtension("document.pdf"));
        QVERIFY(platform::hasPdfExtension("DOCUMENT.PDF"));
        QVERIFY(!platform::hasPdfExtension("document.txt"));
        QVERIFY(!platform::hasPdfExtension("pdf"));
    }

    void testCommandLineExtractionPreservesUnicodeAndSpaces() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString pdf = dir.path() + QStringLiteral("/Unicode Déjà vu file.pdf");
        const QString upper = dir.path() + QStringLiteral("/Invoice.PDF");
        const QString text = dir.path() + QStringLiteral("/notes.txt");
        for (const QString& path : {pdf, upper, text}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("data");
        }

        const QStringList arguments{
            QStringLiteral("--ignored"),
            pdf,
            text,
            upper,
            dir.path() + QStringLiteral("/missing.pdf")};
        const auto extracted = platform::extractPdfPaths(arguments);
        QCOMPARE(extracted.size(), std::size_t(2));
        QCOMPARE(
            QString::fromStdU16String(extracted[0].u16string()),
            QFileInfo(pdf).absoluteFilePath());
        QCOMPARE(
            QString::fromStdU16String(extracted[1].u16string()),
            QFileInfo(upper).absoluteFilePath());
    }

    void testSingleInstanceForwardsUnicodePaths() {
        const QString key = QStringLiteral("test-") +
                            QUuid::createUuid().toString(QUuid::WithoutBraces);
        platform::SingleInstance primary(key);
        QVERIFY(primary.tryBecomePrimary());
        QVERIFY(primary.isPrimary());

        QSignalSpy spy(&primary, &platform::SingleInstance::openRequested);
        // Give the primary a chance to service the probe connection before the
        // secondary connects for real (in the app the event loop is running).
        QCoreApplication::processEvents();

        platform::SingleInstance secondary(key);
        QVERIFY(!secondary.tryBecomePrimary());
        QVERIFY(!secondary.isPrimary());

        const QStringList paths{
            QStringLiteral("C:/Docs/Déjà vu.pdf"),
            QStringLiteral("C:/Docs/with space and ünicode.pdf")};
        // Send from a worker thread while the main thread runs the primary's
        // event loop, mirroring a real second process.
        bool sent = false;
        std::thread sender([&]() { sent = secondary.sendOpenRequest(paths); });
        QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 3000);
        sender.join();
        QVERIFY(sent);
        QCOMPARE(spy.at(0).at(0).toStringList(), paths);
    }


    void testPlatformBackendIntegration() {
        qInfo() << "[platform-integration] createDefault: begin";
        auto services = platform::PlatformServices::createDefault();
        qInfo() << "[platform-integration] createDefault: complete";
        QVERIFY(services.fileAssociation);
        QVERIFY(services.recycleBin);

#if defined(Q_OS_WIN)
        QVERIFY(services.fileAssociation->isSupported());
        QVERIFY(services.recycleBin->isSupported());

        const auto executable = std::filesystem::path(
            QCoreApplication::applicationFilePath().toStdWString());
        const auto registration = services.fileAssociation->registerForCurrentUser(executable);
        QVERIFY2(registration.has_value(), "Windows PDF Open With registration failed.");
        QVERIFY(services.fileAssociation->isRegisteredForCurrentUser());

        // Do not leave test registrations in the runner's user registry.
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Vellum.pdf");
        HKEY openWithKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER,
                          L"Software\\Classes\\.pdf\\OpenWithProgids",
                          0, KEY_SET_VALUE, &openWithKey) == ERROR_SUCCESS) {
            RegDeleteValueW(openWithKey, L"Vellum.pdf");
            RegCloseKey(openWithKey);
        }
        RegDeleteTreeW(HKEY_CURRENT_USER, L"Software\\Classes\\Applications\\Vellum.exe");

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString filePath = dir.filePath(QStringLiteral("recycle-test.txt"));
        QFile file(filePath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("temporary");
        file.close();
        const auto trashed = services.recycleBin->moveToRecycleBin(
            std::filesystem::path(filePath.toStdWString()));
        QVERIFY2(trashed.has_value(), "Windows Recycle Bin operation failed.");
        QVERIFY(!QFileInfo::exists(filePath));

#elif defined(Q_OS_LINUX)
        QVERIFY(services.fileAssociation->isSupported());

        QTemporaryDir dataHome;
        QTemporaryDir configHome;
        QVERIFY(dataHome.isValid());
        QVERIFY(configHome.isValid());
        const QByteArray oldDataHome = qgetenv("XDG_DATA_HOME");
        const QByteArray oldConfigHome = qgetenv("XDG_CONFIG_HOME");
        qputenv("XDG_DATA_HOME", dataHome.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", configHome.path().toUtf8());

        const QString mimeApps = configHome.filePath(QStringLiteral("mimeapps.list"));
        QFile mimeFile(mimeApps);
        QVERIFY(mimeFile.open(QIODevice::WriteOnly | QIODevice::Text));
        mimeFile.write("[Default Applications]\n"
                       "application/pdf=existing-default.desktop;\n"
                       "[Added Associations]\n"
                       "application/pdf=existing-association.desktop;\n");
        mimeFile.close();

        const auto executable = std::filesystem::path(
            QCoreApplication::applicationFilePath().toStdString());
        const auto registration = services.fileAssociation->registerForCurrentUser(executable);
        QVERIFY2(registration.has_value(), "Linux XDG PDF registration failed.");
        QVERIFY(services.fileAssociation->isRegisteredForCurrentUser());

        QFile verifyMime(mimeApps);
        QVERIFY(verifyMime.open(QIODevice::ReadOnly | QIODevice::Text));
        const QByteArray mimeContents = verifyMime.readAll();
        QVERIFY(mimeContents.contains("application/pdf=existing-default.desktop;"));
        QVERIFY(mimeContents.contains("vellum.desktop;existing-association.desktop;"));
        const QString desktopPath = dataHome.path() +
            QStringLiteral("/applications/vellum.desktop");
        QFile desktopFile(desktopPath);
        QVERIFY(desktopFile.open(QIODevice::ReadOnly | QIODevice::Text));
        const QByteArray desktopContents = desktopFile.readAll();
        QVERIFY(desktopContents.contains("MimeType=application/pdf;"));
        QVERIFY(desktopContents.contains("Exec="));

        if (oldDataHome.isNull()) qunsetenv("XDG_DATA_HOME");
        else qputenv("XDG_DATA_HOME", oldDataHome);
        if (oldConfigHome.isNull()) qunsetenv("XDG_CONFIG_HOME");
        else qputenv("XDG_CONFIG_HOME", oldConfigHome);

        if (services.recycleBin->isSupported()) {
            QTemporaryDir dir;
            QVERIFY(dir.isValid());
            const QString filePath = dir.filePath(QStringLiteral("trash-test.txt"));
            QFile file(filePath);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("temporary");
            file.close();
            const auto trashed = services.recycleBin->moveToRecycleBin(
                std::filesystem::path(filePath.toStdString()));
            QVERIFY2(trashed.has_value(), "Linux gio trash operation failed.");
            QVERIFY(!QFileInfo::exists(filePath));
        }

#elif defined(Q_OS_MACOS)
        qInfo() << "[platform-integration] macOS capability checks";
        QVERIFY(services.fileAssociation->isSupported());
        QVERIFY(services.recycleBin->isSupported());

        // NSFileManager::trashItemAtURL relies on the user's macOS session and
        // Finder/Launch Services state. Calling it from a headless GitHub runner
        // can crash inside AppKit rather than returning an NSError. Keep the
        // capability check in CI; run the destructive integration check only
        // when explicitly requested on an interactive macOS host.
        if (qEnvironmentVariableIsSet("VELLUM_TEST_MACOS_TRASH")) {
            QTemporaryDir dir;
            QVERIFY(dir.isValid());
            const QString filePath = dir.filePath(QStringLiteral("trash-test.txt"));
            QFile file(filePath);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("temporary");
            file.close();
            const auto trashed = services.recycleBin->moveToRecycleBin(
                std::filesystem::path(filePath.toStdString()));
            QVERIFY2(trashed.has_value(), "macOS Finder Trash operation failed.");
            QVERIFY(!QFileInfo::exists(filePath));
        }

        qInfo() << "[platform-integration] before Launch Services registration";
        const QString appExecutable = qEnvironmentVariable("VELLUM_TEST_APP_EXECUTABLE");
        if (!appExecutable.isEmpty()) {
            qInfo() << "[platform-integration] executable:" << appExecutable;
            const auto registration = services.fileAssociation->registerForCurrentUser(
                std::filesystem::path(appExecutable.toStdString()));
            qInfo() << "[platform-integration] registration returned";
            QVERIFY2(registration.has_value(),
                     qPrintable(QStringLiteral("Launch Services registration failed: %1 (OSStatus)")
                                    .arg(QString::fromStdString(registration.error().context))));
            qInfo() << "[platform-integration] before isRegisteredForCurrentUser";
            QVERIFY(services.fileAssociation->isRegisteredForCurrentUser());
            qInfo() << "[platform-integration] isRegisteredForCurrentUser returned";
        } else {
            const auto invalidBundle = services.fileAssociation->registerForCurrentUser(
                std::filesystem::path(QCoreApplication::applicationFilePath().toStdString()));
            QVERIFY(!invalidBundle.has_value());
        }
#endif
    }

    void testPlatformServicesExposeInterfaces() {
        const auto services = platform::PlatformServices::createDefault();
        QVERIFY(services.fileAssociation != nullptr);
        QVERIFY(services.recycleBin != nullptr);
        QVERIFY(services.fileDialog != nullptr);
#if defined(Q_OS_WIN)
        QVERIFY(services.fileAssociation->isSupported());
        QVERIFY(services.recycleBin->isSupported());
#elif defined(Q_OS_LINUX)
        QVERIFY(services.fileAssociation->isSupported());
#elif defined(Q_OS_MACOS)
        QVERIFY(services.fileAssociation->isSupported());
        QVERIFY(services.recycleBin->isSupported());
#endif
    }
};

QTEST_GUILESS_MAIN(TestPlatform)
#include "test_platform.moc"
