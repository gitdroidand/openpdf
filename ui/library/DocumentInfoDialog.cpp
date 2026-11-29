#include "library/DocumentInfoDialog.hpp"
#include "icons/IconProvider.hpp"
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace openpdf::ui {

namespace {

QString formatFileSize(uint64_t bytes) {
    if (bytes >= 1024ull * 1024ull * 1024ull) {
        return QString::number(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 'f', 2) + QStringLiteral(" GB");
    }
    if (bytes >= 1024ull * 1024ull) {
        return QString::number(static_cast<double>(bytes) / (1024.0 * 1024.0), 'f', 2) + QStringLiteral(" MB");
    }
    if (bytes >= 1024ull) {
        return QString::number(static_cast<double>(bytes) / 1024.0, 'f', 1) + QStringLiteral(" KB");
    }
    return QString::number(bytes) + QStringLiteral(" bytes");
}

QString formatDate(int64_t epochMs) {
    if (epochMs <= 0) return {};
    return QDateTime::fromMSecsSinceEpoch(epochMs).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

QString fromUtf8(const std::string& value) {
    return QString::fromStdString(value);
}

} // namespace

DocumentInfoDialog::DocumentInfoDialog(
    const domain::LibraryEntry& entry,
    const QString& thumbnailPath,
    QWidget* parent)
    : QDialog(parent) {
    setWindowTitle(QStringLiteral("Document Information"));
    setModal(true);
    resize(640, 560);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(20, 20, 20, 16);
    root->setSpacing(14);

    auto* header = new QHBoxLayout();
    header->setSpacing(18);

    auto* preview = new QLabel(this);
    preview->setFixedSize(150, 196);
    preview->setAlignment(Qt::AlignCenter);
    preview->setStyleSheet(QStringLiteral("border: 1px solid palette(mid); border-radius: 8px;"));
    QPixmap pixmap(thumbnailPath);
    if (!pixmap.isNull()) {
        preview->setPixmap(pixmap.scaled(140, 186, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    } else {
        preview->setPixmap(
            IconProvider::icon(AppIcon::Document, palette().color(QPalette::WindowText), 64)
                .pixmap(64, 64));
    }
    header->addWidget(preview, 0, Qt::AlignTop);

    auto* titleBlock = new QVBoxLayout();
    auto* title = new QLabel(fromUtf8(entry.title.empty() ? entry.fileName : entry.title), this);
    title->setWordWrap(true);
    QFont titleFont = title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() + 3.0);
    titleFont.setWeight(QFont::DemiBold);
    title->setFont(titleFont);
    titleBlock->addWidget(title);

    auto* subtitle = new QLabel(fromUtf8(entry.fileName), this);
    subtitle->setWordWrap(true);
    subtitle->setStyleSheet(QStringLiteral("color: palette(mid);"));
    titleBlock->addWidget(subtitle);

    auto* status = new QLabel(
        entry.isAvailable ? QStringLiteral("Available") : QStringLiteral("File unavailable"),
        this);
    status->setStyleSheet(entry.isAvailable
                              ? QStringLiteral("color: #2E7D32; font-weight: 600;")
                              : QStringLiteral("color: #C62828; font-weight: 600;"));
    titleBlock->addWidget(status);
    titleBlock->addStretch();
    header->addLayout(titleBlock, 1);
    root->addLayout(header);

    auto* separator = new QFrame(this);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Plain);
    root->addWidget(separator);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* formHost = new QWidget(scroll);
    auto* form = new QFormLayout(formHost);
    form->setContentsMargins(0, 0, 8, 0);
    form->setHorizontalSpacing(18);
    form->setVerticalSpacing(8);
    form->setLabelAlignment(Qt::AlignRight | Qt::AlignTop);

    auto addRawField = [&](const QString& label, const QString& value) {
        if (value.isEmpty()) return;
        auto* valueLabel = new QLabel(value, formHost);
        valueLabel->setWordWrap(true);
        valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
        form->addRow(label, valueLabel);
    };

    addRawField(QStringLiteral("File name"), fromUtf8(entry.fileName));
    addRawField(QStringLiteral("Full path"), fromUtf8(entry.filePath));
    addRawField(QStringLiteral("File size"), formatFileSize(entry.fileSizeBytes));
    addRawField(QStringLiteral("Page count"), entry.pageCount > 0 ? QString::number(entry.pageCount) : QString());
    addRawField(QStringLiteral("Title"), fromUtf8(entry.title));
    addRawField(QStringLiteral("Author"), fromUtf8(entry.author));
    addRawField(QStringLiteral("Subject"), fromUtf8(entry.subject));
    addRawField(QStringLiteral("Creator"), fromUtf8(entry.creator));
    addRawField(QStringLiteral("Producer"), fromUtf8(entry.producer));
    addRawField(QStringLiteral("Creation date"), fromUtf8(entry.creationDate));
    addRawField(QStringLiteral("Modification date"), fromUtf8(entry.modificationDate));
    addRawField(QStringLiteral("Date added"), formatDate(entry.addedAtEpochMs));
    addRawField(QStringLiteral("Last indexed"), formatDate(entry.lastIndexedEpochMs));
    addRawField(
        QStringLiteral("Reading position"),
        entry.lastReadPage > 0 ? QStringLiteral("Page %1").arg(entry.lastReadPage + 1) : QString());
    addRawField(
        QStringLiteral("Availability"),
        entry.isAvailable ? QStringLiteral("Available") : QStringLiteral("File unavailable"));
    addRawField(QStringLiteral("Registered folder"), fromUtf8(entry.folderRoot));

    scroll->setWidget(formHost);
    root->addWidget(scroll, 1);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    auto* copyPath = buttons->addButton(QStringLiteral("Copy Path"), QDialogButtonBox::ActionRole);
    connect(copyPath, &QPushButton::clicked, this, [path = fromUtf8(entry.filePath)]() {
        QApplication::clipboard()->setText(path);
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    root->addWidget(buttons);
}

} // namespace openpdf::ui
