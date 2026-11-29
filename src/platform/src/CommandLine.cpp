#include "openpdf/platform/CommandLine.hpp"
#include <QFileInfo>

namespace openpdf::platform {

bool hasPdfExtension(const QString& path) {
    return path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive);
}

std::vector<std::filesystem::path> extractPdfPaths(const QStringList& arguments) {
    std::vector<std::filesystem::path> files;
    for (const QString& argument : arguments) {
        if (argument.isEmpty() || argument.startsWith(QLatin1Char('-'))) {
            continue;
        }
        const QFileInfo info(argument);
        if (info.exists() && info.isFile() && hasPdfExtension(info.fileName())) {
            files.emplace_back(info.absoluteFilePath().toStdU16String());
        }
    }
    return files;
}

} // namespace openpdf::platform
