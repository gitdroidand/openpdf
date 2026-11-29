#include "openpdf/infrastructure/DocumentIdentity.hpp"
#include <QCryptographicHash>
#include <QFile>
#include <QFileInfo>

namespace openpdf::infrastructure {

core::Result<std::string> DocumentIdentity::computeId(const std::filesystem::path& filePath) {
    const QString path = QString::fromStdU16String(filePath.u16string());
    QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::FileNotFound,
            "File does not exist",
            filePath.string()));
    }

    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::FileAccessDenied,
            "Cannot open file for identity computation",
            filePath.string()));
    }

    QCryptographicHash hash(QCryptographicHash::Sha256);
    const qint64 size = file.size();
    hash.addData(QByteArray::number(size));

    constexpr qint64 kChunkSize = 65536;
    if (size <= kChunkSize * 2) {
        hash.addData(file.readAll());
    } else {
        hash.addData(file.read(kChunkSize));
        file.seek(size - kChunkSize);
        hash.addData(file.read(kChunkSize));
    }

    // Include canonical path to disambiguate identical copies in different library folders
    hash.addData(info.canonicalFilePath().toUtf8());
    return hash.result().toHex().toStdString();
}

} // namespace openpdf::infrastructure
