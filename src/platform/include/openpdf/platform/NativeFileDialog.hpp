#pragma once

#include <QString>
#include <QStringList>
#include <QWidget>

namespace openpdf::platform {

/// Platform-neutral native dialog contract used by presentation code.
class INativeFileDialog {
public:
    virtual ~INativeFileDialog() = default;

    [[nodiscard]] virtual QStringList selectPdfFiles(QWidget* parent) = 0;
    [[nodiscard]] virtual QString selectFolder(QWidget* parent, const QString& title = {}) = 0;
};

[[nodiscard]] INativeFileDialog* createNativeFileDialog();

} // namespace openpdf::platform
