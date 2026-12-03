#include "PlatformBackend.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>

namespace openpdf::platform::detail {
namespace {
constexpr auto kDesktopFileName = "vellum.desktop";

QString nativePath(const std::filesystem::path& path) {
    const auto bytes = path.u8string();
    return QString::fromUtf8(reinterpret_cast<const char*>(bytes.data()),
                             static_cast<qsizetype>(bytes.size()));
}

QString applicationsDirectory() {
    const QString dataHome = qEnvironmentVariable(
        "XDG_DATA_HOME", QDir::homePath() + QStringLiteral("/.local/share"));
    return QDir::cleanPath(dataHome + QStringLiteral("/applications"));
}

QString mimeAppsPath() {
    const QString configHome = qEnvironmentVariable(
        "XDG_CONFIG_HOME", QDir::homePath() + QStringLiteral("/.config"));
    return QDir::cleanPath(configHome + QStringLiteral("/mimeapps.list"));
}

QStringList addedPdfAssociations(const QStringList& lines) {
    bool inSection = false;
    for (const QString& line : lines) {
        const QString trimmed = line.trimmed();
        if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
            inSection = trimmed == QStringLiteral("[Added Associations]");
            continue;
        }
        if (!inSection || trimmed.isEmpty() || trimmed.startsWith(QLatin1Char('#'))) continue;
        const qsizetype equals = trimmed.indexOf(QLatin1Char('='));
        if (equals < 0 || trimmed.left(equals).trimmed() != QStringLiteral("application/pdf")) continue;
        QStringList values = trimmed.mid(equals + 1).split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (QString& value : values) value = value.trimmed();
        values.removeAll(QString());
        return values;
    }
    return {};
}

// XDG mimeapps.list uses semicolon-delimited lists. QSettings' INI string-list
// encoding is not compatible, so update only this key and preserve other data.
bool updateAddedPdfAssociation(const QString& desktopId) {
    const QString configDirectory = QFileInfo(mimeAppsPath()).absolutePath();
    if (!QDir().mkpath(configDirectory)) return false;

    QFile file(mimeAppsPath());
    QStringList lines;
    bool hadTrailingNewline = false;
    if (file.exists()) {
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
        const QByteArray original = file.readAll();
        hadTrailingNewline = original.endsWith('\n');
        lines = QString::fromUtf8(original).split(QLatin1Char('\n'));
        if (hadTrailingNewline && !lines.isEmpty()) lines.removeLast();
        file.close();
    }

    qsizetype sectionStart = -1;
    qsizetype sectionEnd = lines.size();
    qsizetype associationLine = -1;
    bool inSection = false;
    for (qsizetype i = 0; i < lines.size(); ++i) {
        const QString trimmed = lines.at(i).trimmed();
        if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']'))) {
            if (inSection) { sectionEnd = i; break; }
            if (trimmed == QStringLiteral("[Added Associations]")) {
                sectionStart = i;
                inSection = true;
            }
            continue;
        }
        if (inSection && !trimmed.isEmpty() && !trimmed.startsWith(QLatin1Char('#'))) {
            const qsizetype equals = trimmed.indexOf(QLatin1Char('='));
            if (equals >= 0 && trimmed.left(equals).trimmed() == QStringLiteral("application/pdf"))
                associationLine = i;
        }
    }

    QStringList values = addedPdfAssociations(lines);
    values.removeAll(desktopId);
    values.prepend(desktopId);
    const QString entry = QStringLiteral("application/pdf=") +
                          values.join(QLatin1Char(';')) + QLatin1Char(';');

    if (sectionStart < 0) {
        if (!lines.isEmpty() && !lines.back().isEmpty()) lines.append(QString());
        lines.append(QStringLiteral("[Added Associations]"));
        lines.append(entry);
    } else if (associationLine >= 0) {
        lines[associationLine] = entry;
    } else {
        lines.insert(sectionEnd, entry);
    }

    QByteArray output = lines.join(QLatin1Char('\n')).toUtf8();
    if (hadTrailingNewline || !output.isEmpty()) output.append('\n');
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) return false;
    const bool written = file.write(output) == output.size() && file.flush();
    file.close();
    return written;
}

QString escapeDesktopExecArgument(QString value) {
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    value.replace(QChar(96), QString(QChar(92)) + QChar(96));
    value.replace(QLatin1Char('$'), QStringLiteral("\\$"));
    value.replace(QLatin1Char('%'), QStringLiteral("%%"));
    return value;
}

class LinuxFileAssociation final : public IFileAssociation {
public:
    bool isSupported() const noexcept override { return true; }

    bool isRegisteredForCurrentUser() const override {
        const QString desktopFile = applicationsDirectory() + QLatin1Char('/') +
                                    QString::fromLatin1(kDesktopFileName);
        if (!QFileInfo(desktopFile).isFile()) return false;
        QFile file(mimeAppsPath());
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return false;
        return addedPdfAssociations(
            QString::fromUtf8(file.readAll()).split(QLatin1Char('\n')))
            .contains(QString::fromLatin1(kDesktopFileName));
    }

    core::VoidResult registerForCurrentUser(const std::filesystem::path& executablePath) override {
        const QString executable = QFileInfo(nativePath(executablePath)).absoluteFilePath();
        if (executable.isEmpty() || !QFileInfo(executable).isExecutable()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::InvalidArgument, "Vellum executable path is invalid.",
                executable.toStdString()));
        }

        const QString applications = applicationsDirectory();
        if (!QDir().mkpath(applications)) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied, "Cannot create the user's applications directory."));
        }

        const QString desktopContent =
            QStringLiteral("[Desktop Entry]\n"
                           "Type=Application\n"
                           "Name=Vellum\n"
                           "Comment=PDF Reader and Document Workspace\n"
                           "Exec=\"%1\" %u\n"
                           "Terminal=false\n"
                           "Categories=Office;Viewer;\n"
                           "MimeType=application/pdf;\n")
                .arg(escapeDesktopExecArgument(executable));
        QFile desktopFile(applications + QLatin1Char('/') + QString::fromLatin1(kDesktopFileName));
        const QByteArray desktopBytes = desktopContent.toUtf8();
        if (!desktopFile.open(QIODevice::WriteOnly | QIODevice::Truncate) ||
            desktopFile.write(desktopBytes) != desktopBytes.size() || !desktopFile.flush()) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied, "Cannot write Vellum desktop entry."));
        }
        desktopFile.close();

        if (!updateAddedPdfAssociation(QString::fromLatin1(kDesktopFileName))) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::FileAccessDenied, "Cannot update the user's XDG MIME associations."));
        }

        const QString updater = QStandardPaths::findExecutable(QStringLiteral("update-desktop-database"));
        if (!updater.isEmpty()) QProcess::startDetached(updater, {applications});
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
                core::ErrorCode::InvalidArgument, "The file to trash does not exist.",
                path.toStdString()));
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
