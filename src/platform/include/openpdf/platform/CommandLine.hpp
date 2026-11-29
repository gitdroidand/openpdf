#pragma once

#include <QString>
#include <QStringList>
#include <filesystem>
#include <vector>

namespace openpdf::platform {

/// Parses process arguments into the PDF files that should be opened.
/// Arguments are already Unicode-decoded by Qt; spaces and non-ASCII
/// characters are preserved. Non-PDF arguments are ignored.
[[nodiscard]] std::vector<std::filesystem::path> extractPdfPaths(const QStringList& arguments);

/// Returns true when the path has a .pdf extension (case-insensitive).
[[nodiscard]] bool hasPdfExtension(const QString& path);

} // namespace openpdf::platform
