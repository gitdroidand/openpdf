#include "PlatformBackend.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>

namespace openpdf::platform::detail {
namespace {

QString nativePath(const std::filesystem::path& path) {
    const auto bytes = path.u8string();
    return QString::fromUtf8(reinterpret_cast<const char*>(bytes.data()),
                             static_cast<qsizetype>(bytes.size()));
}

class LinuxFileAssociation final : public IFileAssociation {
public:
    bool isSupported() const noexcept override { return true; }

    bool isRegisteredForCurrentUser() const override {
        const QString applications = QDir::homePath() + QStringLiteral("/.local/share/applications");
        const QString desktopFile = applications + QStringLiteral("/vellum.desktop");
        if (!QFileInfo::exists(desktopFile)) return false;
        QSettings mimeApps(QDir::homePath() + QStringLiteral("/.config/mimeapps.list"),
                           QSettings::IniFormat);
        mimeApps.beginGroup(QStringLiteral("Added Associations"));
        return mimeApps.value(QStringLiteral("application/pdf")).toStringList()
            .contains(QStringLiteral("vellum.desktop"));
    }

    core::VoidResult registerForCurrentUser(const std::filesystem::path& executablePath) override {
        const QString executable = nativePath(executablePath);
        if (executable.isEmpty() || !QFileInfo(executable).isExecutable()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument, "Vellum executable path is invalid.", executable.toStdString()));
        }

        const QString applications = QDir::homePath() + QStringLiteral("/.local/share/applications");
        if (!QDir().mkpath(applications)) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied, "Cannot create the user's applications directory."));
        }

        QString escaped = executable;
        escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
        escaped.replace(QLatin1Char('"'), QStringLiteral("\\\""));
        const QString desktopContent =
            QStringLiteral("[Desktop Entry]\n"
                           "Type=Application\n"
                           "Name=Vellum\n"
                           "Comment=PDF Reader and Document Workspace\n"
                           "Exec=\"%1\" %u\n"
                           "Terminal=false\n"
                           "Categories=Office;Viewer;\n"
                           "MimeType=application/pdf;\n")
                .arg(escaped);
        QFile desktopFile(applications + QStringLiteral("/vellum.desktop"));
        if (!desktopFile.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            desktopFile.write(desktopContent.toUtf8()) != desktopContent.toUtf8().size()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied, "Cannot write Vellum desktop entry."));
        }
        desktopFile.close();

        const QString configDir = QDir::homePath() + QStringLiteral("/.config");
        if (!QDir().mkpath(configDir)) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied, "Cannot create the user's configuration directory."));
        }
        QSettings mimeApps(configDir + QStringLiteral("/mimeapps.list"), QSettings::IniFormat);
        mimeApps.beginGroup(QStringLiteral("Added Associations"));
        QStringList associations = mimeApps.value(QStringLiteral("application/pdf")).toStringList();
        if (!associations.contains(QStringLiteral("vellum.desktop")))
            associations.prepend(QStringLiteral("vellum.desktop"));
        mimeApps.setValue(QStringLiteral("application/pdf"), associations);
        mimeApps.endGroup();
        mimeApps.sync();
        if (mimeApps.status() != QSettings::NoError) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied, "Cannot update the user's MIME associations."));
        }

        QProcess::startDetached(QStringLiteral("update-desktop-database"), {applications});
        return {};
    }
};

class LinuxRecycleBin final : public IRecycleBin {
public:
    bool isSupported() const noexcept override {
        return !QStandardPaths::findExecutable(QStringLiteral("gio")).isEmpty();
    }

    core::VoidResult moveToRecycleBin(const std::filesystem::path& filePath) override {
        const QString path = nativePath(filePath);
        if (path.isEmpty() || !QFileInfo::exists(path)) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument, "The file to trash does not exist.", path.toStdString()));
        }
        const QString gio = QStandardPaths::findExecutable(QStringLiteral("gio"));
        if (gio.isEmpty()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::NotSupported, "The gio utility is unavailable."));
        }
        QProcess process;
        process.start(gio, {QStringLiteral("trash"), path});
        if (!process.waitForStarted(2000) || !process.waitForFinished(15000) ||
            process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0) {
            const QString error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied,
                error.isEmpty() ? "The file could not be moved to Trash." : error.toStdString(),
                path.toStdString()));
        }
        return {};
    }
};

} // namespace

std::shared_ptr<IFileAssociation> createPlatformFileAssociation() {
    return std::make_shared<LinuxFileAssociation>();
}

std::shared_ptr<IRecycleBin> createPlatformRecycleBin() {
    return std::make_shared<LinuxRecycleBin>();
}

} // namespace openpdf::platform::detail
