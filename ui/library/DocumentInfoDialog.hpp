#pragma once

#include "openpdf/domain/LibraryEntry.hpp"
#include <QDialog>
#include <QString>

namespace openpdf::ui {

class DocumentInfoDialog : public QDialog {
    Q_OBJECT
public:
    DocumentInfoDialog(
        const domain::LibraryEntry& entry,
        const QString& thumbnailPath,
        QWidget* parent = nullptr);
};

} // namespace openpdf::ui
