#include "openpdf/platform/CommandLine.hpp"
#include "openpdf/platform/PlatformServices.hpp"
#include "openpdf/platform/SingleInstance.hpp"
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest/QtTest>
#include <memory>
#include <thread>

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
#endif
    }
};

QTEST_GUILESS_MAIN(TestPlatform)
#include "test_platform.moc"
