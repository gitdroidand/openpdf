#include "home/HomeScreen.hpp"
#include "icons/IconProvider.hpp"
#include <QFileDialog>
#include <QFrame>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QVBoxLayout>

namespace openpdf::ui {

HomeScreen::HomeScreen(
    std::shared_ptr<application::DocumentService> docService,
    std::shared_ptr<workspace::LibraryService> libraryService,
    std::shared_ptr<infrastructure::SettingsService> settingsService,
    ThemeManager* themeManager,
    QWidget* parent)
    : QWidget(parent)
    , docService_(std::move(docService))
    , libraryService_(std::move(libraryService))
    , settingsService_(std::move(settingsService))
    , themeManager_(themeManager) {
    setupUi();
    refresh();
}

void HomeScreen::setupUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(28, 24, 28, 24);
    root->setSpacing(18);

    // Header
    auto* header = new QHBoxLayout();
    auto* title = new QLabel("Document Workspace", this);
    title->setStyleSheet("font-size: 20px; font-weight: 600;");
    header->addWidget(title);
    header->addStretch();

    const QColor iconColor = themeManager_->tokens().primaryText;

    auto* importBtn = new QPushButton("Import PDF", this);
    importBtn->setObjectName("PrimaryButton");
    importBtn->setIcon(IconProvider::icon(AppIcon::Import, themeManager_->tokens().accentText));
    connect(importBtn, &QPushButton::clicked, this, &HomeScreen::onImportClicked);

    auto* addFolderBtn = new QPushButton("Add Folder", this);
    addFolderBtn->setIcon(IconProvider::icon(AppIcon::Folder, iconColor));
    connect(addFolderBtn, &QPushButton::clicked, this, &HomeScreen::onAddFolderClicked);

    auto* rescanBtn = new QPushButton("Rescan", this);
    connect(rescanBtn, &QPushButton::clicked, this, &HomeScreen::onRescanClicked);

    header->addWidget(addFolderBtn);
    header->addWidget(rescanBtn);
    header->addWidget(importBtn);
    root->addLayout(header);

    // Engine status banner
    engineStatusLabel_ = new QLabel(this);
    engineStatusLabel_->setWordWrap(true);
    engineStatusLabel_->setStyleSheet("padding: 8px 12px; border-radius: 6px;");
    root->addWidget(engineStatusLabel_);

    // Continue Reading
    continueBtn_ = new QPushButton("No recent document to continue", this);
    continueBtn_->setEnabled(false);
    continueBtn_->setMinimumHeight(40);
    connect(continueBtn_, &QPushButton::clicked, this, [this]() {
        if (!continueFilePath_.isEmpty()) {
            emit openFileRequested(continueFilePath_);
        }
    });
    root->addWidget(continueBtn_);

    // Columns: Pinned & Recent | Library
    auto* columns = new QHBoxLayout();
    columns->setSpacing(16);

    auto* leftCol = new QVBoxLayout();
    leftCol->addWidget(new QLabel("Pinned", this));
    pinnedList_ = new QListWidget(this);
    connect(pinnedList_, &QListWidget::itemActivated, this, &HomeScreen::onItemActivated);
    leftCol->addWidget(pinnedList_, 1);

    leftCol->addWidget(new QLabel("Recent", this));
    recentList_ = new QListWidget(this);
    connect(recentList_, &QListWidget::itemActivated, this, &HomeScreen::onItemActivated);
    leftCol->addWidget(recentList_, 2);

    auto* rightCol = new QVBoxLayout();
    rightCol->addWidget(new QLabel("Library", this));
    libraryList_ = new QListWidget(this);
    libraryList_->setIconSize(QSize(40, 56));
    connect(libraryList_, &QListWidget::itemActivated, this, &HomeScreen::onItemActivated);
    rightCol->addWidget(libraryList_, 1);

    emptyStateLabel_ = new QLabel(
        "Your library is empty.\nImport a PDF or add a folder to index your documents.",
        this);
    emptyStateLabel_->setAlignment(Qt::AlignCenter);
    emptyStateLabel_->setStyleSheet("padding: 24px;");
    rightCol->addWidget(emptyStateLabel_);

    columns->addLayout(leftCol, 1);
    columns->addLayout(rightCol, 2);
    root->addLayout(columns, 1);
}

void HomeScreen::refresh() {
    if (docService_->isEngineAvailable()) {
        engineStatusLabel_->setText("PDF Engine: " + QString::fromStdString(docService_->engineStatusMessage()));
    } else {
        engineStatusLabel_->setText("PDF Engine Unavailable: " + QString::fromStdString(docService_->engineStatusMessage()));
    }

    libraryService_->refreshAvailability();

    if (auto recent = libraryService_->recentDocuments(15); recent.has_value()) {
        populateList(recentList_, *recent);
        if (!recent->empty()) {
            const auto& top = recent->front();
            continueFilePath_ = QString::fromStdString(top.filePath);
            continueBtn_->setText("Continue Reading: " + QString::fromStdString(top.title));
            continueBtn_->setEnabled(true);
        } else {
            continueFilePath_.clear();
            continueBtn_->setText("No recent document to continue");
            continueBtn_->setEnabled(false);
        }
    }

    if (auto pinned = libraryService_->pinnedDocuments(); pinned.has_value()) {
        populateList(pinnedList_, *pinned);
    }

    if (auto all = libraryService_->allEntries(); all.has_value()) {
        populateList(libraryList_, *all);
        const bool isEmpty = all->empty();
        emptyStateLabel_->setVisible(isEmpty);
        libraryList_->setVisible(!isEmpty);
    }
}

void HomeScreen::populateList(QListWidget* list, const std::vector<domain::LibraryEntry>& entries) {
    list->clear();
    for (const auto& e : entries) {
        QString label = QString::fromStdString(e.title.empty() ? e.fileName : e.title);
        if (!e.isAvailable) {
            label += " (Unavailable)";
        }
        auto* item = new QListWidgetItem(label, list);
        item->setData(Qt::UserRole, QString::fromStdString(e.filePath));
        item->setToolTip(QString::fromStdString(e.filePath));
        const auto thumbPath = libraryService_->thumbnailPathFor(e.documentId);
        if (!thumbPath.empty() && QFileInfo::exists(QString::fromStdString(thumbPath.string()))) {
            item->setIcon(QIcon(QString::fromStdString(thumbPath.string())));
        }
        if (!e.isAvailable) {
            item->setFlags(item->flags() & ~Qt::ItemIsEnabled);
        }
    }
}

void HomeScreen::onImportClicked() {
    const QString path = QFileDialog::getOpenFileName(this, "Import PDF", QString(), "PDF Files (*.pdf)");
    if (!path.isEmpty()) {
        emit openFileRequested(path);
    }
}

void HomeScreen::onAddFolderClicked() {
    const QString dir = QFileDialog::getExistingDirectory(this, "Select Folder to Index");
    if (dir.isEmpty()) return;

    auto folders = settingsService_->indexedFolders();
    const std::string dirStr = dir.toStdString();
    if (std::find(folders.begin(), folders.end(), dirStr) == folders.end()) {
        folders.push_back(dirStr);
        settingsService_->setIndexedFolders(folders);
    }
    onRescanClicked();
}

void HomeScreen::onRescanClicked() {
    const auto folders = settingsService_->indexedFolders();
    if (folders.empty()) {
        refresh();
        return;
    }
    auto* watcher = new QFutureWatcher<std::vector<domain::LibraryEntry>>(this);
    connect(watcher, &QFutureWatcher<std::vector<domain::LibraryEntry>>::finished, this, [this, watcher]() {
        libraryService_->commitScannedEntries(watcher->result());
        watcher->deleteLater();
        refresh();
    });
    watcher->setFuture(libraryService_->scanFoldersAsync(folders));
}

void HomeScreen::onItemActivated(QListWidgetItem* item) {
    if (!item) return;
    const QString path = item->data(Qt::UserRole).toString();
    if (!path.isEmpty()) {
        emit openFileRequested(path);
    }
}

} // namespace openpdf::ui
