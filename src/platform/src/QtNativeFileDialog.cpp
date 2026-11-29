#include "openpdf/platform/NativeFileDialog.hpp"
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>

namespace openpdf::platform {

class QtNativeFileDialog final : public INativeFileDialog {
public:
    QStringList selectPdfFiles(QWidget* parent) override {
        return QFileDialog::getOpenFileNames(
            parent,
            QObject::tr("Import PDF Documents"),
            QString(),
            QObject::tr("PDF Documents (*.pdf)"));
    }

    QString selectFolder(QWidget* parent, const QString& title) override {
        return QFileDialog::getExistingDirectory(
            parent,
            title.isEmpty() ? QObject::tr("Select Folder to Scan") : title,
            QDir::homePath(),
            QFileDialog::ShowDirsOnly);
    }
};

INativeFileDialog* createNativeFileDialog() {
    return new QtNativeFileDialog();
}

} // namespace openpdf::platform
