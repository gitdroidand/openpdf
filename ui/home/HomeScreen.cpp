#include "home/HomeScreen.hpp"
#include "icons/IconProvider.hpp"
#include "library/DocumentInfoDialog.hpp"
#include "library/LibraryDelegates.hpp"
#include "library/LibraryModel.hpp"
#include "openpdf/platform/CommandLine.hpp"
#include "openpdf/platform/NativeFileDialog.hpp"
#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QCursor>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDragLeaveEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QStyle>
#include <algorithm>

namespace openpdf::ui {

class DropOverlay : public QWidget {
public:
    explicit DropOverlay(ThemeManager* themeManager, QWidget* parent)
        : QWidget(parent)
        , themeManager_(themeManager) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setAttribute(Qt::WA_NoSystemBackground);
        setVisible(false);
    }

    void setMessage(const QString& message) {
        message_ = message;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        const auto& tokens = themeManager_->tokens();
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        QColor fill = tokens.appBackground;
        fill.setAlpha(235);
        painter.setBrush(fill);
        painter.setPen(QPen(tokens.accent, 2, Qt::DashLine));
        painter.drawRoundedRect(rect().adjusted(8, 8, -8, -8), 12, 12);

        QRect content = rect().adjusted(24, 24, -24, -24);
        IconProvider::icon(AppIcon::Import, tokens.accent, 48)
            .paint(&painter, QRect(content.center().x() - 24, content.center().y() - 62, 48, 48));

        QFont font = painter.font();
        font.setPointSizeF(font.pointSizeF() + 3.0);
        font.setWeight(QFont::DemiBold);
        painter.setFont(font);
        painter.setPen(tokens.primaryText);
        painter.drawText(
            QRect(content.left(), content.center().y(), content.width(), 32),
            Qt::AlignHCenter | Qt::AlignVCenter,
            message_);
    }

private:
    ThemeManager* themeManager_;
    QString message_;
};

namespace {

QString formatCount(int value) {
    return value == 1 ? QStringLiteral("1 document")
                      : QStringLiteral("%1 documents").arg(value);
}

bool isDirectory(const QString& path) {
    return QFileInfo(path).isDir();
}

} // namespace

HomeScreen::HomeScreen(
    std::shared_ptr<application::DocumentService> docService,
    std::shared_ptr<workspace::LibraryService> libraryService,
    std::shared_ptr<infrastructure::SettingsService> settingsService,
    ThemeManager* themeManager,
    platform::PlatformServices platform,
    QWidget* parent)
    : QWidget(parent)
    , docService_(std::move(docService))
    , libraryService_(std::move(libraryService))
    , settingsService_(std::move(settingsService))
    , themeManager_(themeManager)
    , platform_(std::move(platform)) {
    if (!platform_.fileDialog || !platform_.recycleBin || !platform_.fileAssociation) {
        auto defaults = platform::PlatformServices::createDefault();
        if (!platform_.fileDialog) platform_.fileDialog = std::move(defaults.fileDialog);
        if (!platform_.recycleBin) platform_.recycleBin = std::move(defaults.recycleBin);
        if (!platform_.fileAssociation) platform_.fileAssociation = std::move(defaults.fileAssociation);
    }

    setAcceptDrops(true);
    setObjectName(QStringLiteral("HomeScreen"));
    setupUi();
    refresh();

    const auto folders = registeredFolders();
    if (!folders.empty()) {
        firstScan_ = true;
        startScan(folders);
    }
}

HomeScreen::~HomeScreen() {
    if (scanCancel_) {
        scanCancel_->store(true, std::memory_order_relaxed);
    }
    if (scanWatcher_ && scanWatcher_->isRunning()) {
        scanWatcher_->waitForFinished();
    }
    if (watcher_) {
        watcher_->stop();
    }
}

void HomeScreen::setupUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    engineStatusLabel_ = new QLabel(this);
    engineStatusLabel_->setWordWrap(true);
    engineStatusLabel_->setVisible(false);
    engineStatusLabel_->setStyleSheet(
        QStringLiteral("padding: 8px 16px; background-color: rgba(198, 40, 40, 0.12); "
                       "color: #C62828; font-weight: 600;"));
    root->addWidget(engineStatusLabel_);

    stateStack_ = new QStackedWidget(this);
    setupEmptyPage();
    setupScanningPage();
    setupLibraryPage();
    root->addWidget(stateStack_, 1);

    dropOverlay_ = new DropOverlay(themeManager_, this);
    dropOverlay_->setGeometry(rect());

    scanWatcher_ = new QFutureWatcher<workspace::ScanResult>(this);
    connect(scanWatcher_, &QFutureWatcher<workspace::ScanResult>::finished,
            this, &HomeScreen::onScanFinished);
    connect(libraryService_.get(), &workspace::LibraryService::scanProgress,
            this, &HomeScreen::onScanProgress);
    connect(libraryService_.get(), &workspace::LibraryService::thumbnailReady,
            this, [this](const QString&) {
                if (view_) view_->viewport()->update();
            });

    watcher_ = platform::createFileSystemWatcher(this);
    connect(watcher_.get(), &platform::FileSystemWatcher::pathsChanged,
            this, &HomeScreen::onWatchedPathsChanged);
    connect(watcher_.get(), &platform::FileSystemWatcher::watchOverflow,
            this, &HomeScreen::onWatchOverflow);
    connect(watcher_.get(), &platform::FileSystemWatcher::rootUnavailable,
            this, [this](const QString&) { scheduleReconcileScan(); });

    watcherDebounce_ = new QTimer(this);
    watcherDebounce_->setSingleShot(true);
    watcherDebounce_->setInterval(1200);
    connect(watcherDebounce_, &QTimer::timeout, this, [this]() {
        if (!scanning_) {
            startScan(registeredFolders());
        } else {
            pendingRescan_ = true;
        }
    });

    connect(themeManager_, &ThemeManager::themeChanged, this, [this](core::ThemeMode) {
        applyThemedIcons();
        if (view_) view_->viewport()->update();
        if (dropOverlay_) dropOverlay_->update();
    });

    applyThemedIcons();
}

void HomeScreen::setupEmptyPage() {
    emptyPage_ = new QWidget(this);
    auto* layout = new QVBoxLayout(emptyPage_);
    layout->setContentsMargins(40, 40, 40, 40);
    layout->setSpacing(12);
    layout->addStretch(1);

    auto* iconLabel = new QLabel(emptyPage_);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setPixmap(
        IconProvider::icon(AppIcon::Document, themeManager_->tokens().secondaryText, 72)
            .pixmap(72, 72));
    layout->addWidget(iconLabel);

    emptyTitleLabel_ = new QLabel(QStringLiteral("Your PDF Library is empty"), emptyPage_);
    emptyTitleLabel_->setAlignment(Qt::AlignCenter);
    QFont titleFont = emptyTitleLabel_->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() + 7.0);
    titleFont.setWeight(QFont::DemiBold);
    emptyTitleLabel_->setFont(titleFont);
    layout->addWidget(emptyTitleLabel_);

    emptyDescriptionLabel_ = new QLabel(
        QStringLiteral("Select a folder to scan for PDF documents, or drag and drop\n"
                       "a PDF file here."),
        emptyPage_);
    emptyDescriptionLabel_->setAlignment(Qt::AlignCenter);
    emptyDescriptionLabel_->setWordWrap(true);
    emptyDescriptionLabel_->setStyleSheet(
        QStringLiteral("color: %1;").arg(themeManager_->tokens().secondaryText.name()));
    layout->addWidget(emptyDescriptionLabel_);

    layout->addSpacing(10);
    auto* buttons = new QHBoxLayout();
    buttons->setSpacing(10);
    buttons->addStretch(1);
    emptySelectFolderButton_ = new QPushButton(QStringLiteral("Select Folder"), emptyPage_);
    emptySelectFolderButton_->setObjectName(QStringLiteral("PrimaryButton"));
    emptySelectFolderButton_->setMinimumHeight(38);
    connect(emptySelectFolderButton_, &QPushButton::clicked, this, &HomeScreen::onAddFolderClicked);
    buttons->addWidget(emptySelectFolderButton_);

    emptyImportButton_ = new QPushButton(QStringLiteral("Import PDF"), emptyPage_);
    emptyImportButton_->setMinimumHeight(38);
    connect(emptyImportButton_, &QPushButton::clicked, this, &HomeScreen::onImportClicked);
    buttons->addWidget(emptyImportButton_);
    buttons->addStretch(1);
    layout->addLayout(buttons);
    layout->addStretch(1);

    stateStack_->addWidget(emptyPage_);
}

void HomeScreen::setupScanningPage() {
    scanningPage_ = new QWidget(this);
    auto* layout = new QVBoxLayout(scanningPage_);
    layout->setContentsMargins(40, 40, 40, 40);
    layout->setSpacing(14);
    layout->addStretch(1);

    scanLabel_ = new QLabel(QStringLiteral("Scanning PDF Library..."), scanningPage_);
    scanLabel_->setAlignment(Qt::AlignCenter);
    QFont font = scanLabel_->font();
    font.setPointSizeF(font.pointSizeF() + 5.0);
    font.setWeight(QFont::DemiBold);
    scanLabel_->setFont(font);
    layout->addWidget(scanLabel_);

    scanCountLabel_ = new QLabel(QStringLiteral("Looking for PDF documents..."), scanningPage_);
    scanCountLabel_->setAlignment(Qt::AlignCenter);
    scanCountLabel_->setStyleSheet(
        QStringLiteral("color: %1;").arg(themeManager_->tokens().secondaryText.name()));
    layout->addWidget(scanCountLabel_);

    scanProgress_ = new QProgressBar(scanningPage_);
    scanProgress_->setRange(0, 0);
    scanProgress_->setTextVisible(false);
    scanProgress_->setFixedWidth(280);
    scanProgress_->setFixedHeight(8);
    layout->addWidget(scanProgress_, 0, Qt::AlignHCenter);

    scanCancelButton_ = new QPushButton(QStringLiteral("Cancel"), scanningPage_);
    scanCancelButton_->setMinimumHeight(32);
    connect(scanCancelButton_, &QPushButton::clicked, this, &HomeScreen::cancelScan);
    layout->addWidget(scanCancelButton_, 0, Qt::AlignHCenter);

    layout->addStretch(1);
    stateStack_->addWidget(scanningPage_);
}

void HomeScreen::setupLibraryPage() {
    libraryPage_ = new QWidget(this);
    auto* root = new QVBoxLayout(libraryPage_);
    root->setContentsMargins(28, 24, 28, 18);
    root->setSpacing(12);

    // Primary header
    auto* header = new QHBoxLayout();
    header->setSpacing(8);
    auto* title = new QLabel(QStringLiteral("PDF Library"), libraryPage_);
    QFont titleFont = title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() + 6.0);
    titleFont.setWeight(QFont::DemiBold);
    title->setFont(titleFont);
    header->addWidget(title);

    libraryCountLabel_ = new QLabel(libraryPage_);
    libraryCountLabel_->setStyleSheet(
        QStringLiteral("color: %1; padding-left: 4px;").arg(themeManager_->tokens().secondaryText.name()));
    header->addWidget(libraryCountLabel_, 0, Qt::AlignBottom);
    header->addStretch(1);

    addFolderButton_ = new QToolButton(libraryPage_);
    addFolderButton_->setText(QStringLiteral("Add Folder"));
    addFolderButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    addFolderButton_->setToolTip(QStringLiteral("Select a folder to scan for PDF documents"));
    connect(addFolderButton_, &QToolButton::clicked, this, &HomeScreen::onAddFolderClicked);
    header->addWidget(addFolderButton_);

    rescanButton_ = new QToolButton(libraryPage_);
    rescanButton_->setText(QStringLiteral("Rescan"));
    rescanButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    rescanButton_->setToolTip(QStringLiteral("Rescan all registered folders"));
    connect(rescanButton_, &QToolButton::clicked, this, &HomeScreen::onRescanClicked);
    header->addWidget(rescanButton_);

    importButton_ = new QToolButton(libraryPage_);
    importButton_->setText(QStringLiteral("Import PDF"));
    importButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    importButton_->setObjectName(QStringLiteral("PrimaryButton"));
    importButton_->setToolTip(QStringLiteral("Import one or more PDF files"));
    connect(importButton_, &QToolButton::clicked, this, &HomeScreen::onImportClicked);
    header->addWidget(importButton_);
    root->addLayout(header);

    // Secondary controls
    auto* controls = new QHBoxLayout();
    controls->setSpacing(8);

    continueButton_ = new QPushButton(libraryPage_);
    continueButton_->setVisible(false);
    continueButton_->setMinimumHeight(30);
    connect(continueButton_, &QPushButton::clicked, this, [this]() {
        if (!continueFilePath_.isEmpty()) emit openFileRequested(continueFilePath_);
    });
    controls->addWidget(continueButton_);

    auto* sortLabel = new QLabel(QStringLiteral("Sort"), libraryPage_);
    sortLabel->setStyleSheet(QStringLiteral("color: %1;").arg(themeManager_->tokens().secondaryText.name()));
    controls->addWidget(sortLabel);

    sortCombo_ = new QComboBox(libraryPage_);
    sortCombo_->addItem(QStringLiteral("Date Added"), static_cast<int>(domain::LibrarySortCriteria::DateAdded));
    sortCombo_->addItem(QStringLiteral("Name"), static_cast<int>(domain::LibrarySortCriteria::Name));
    sortCombo_->addItem(QStringLiteral("Date Modified"), static_cast<int>(domain::LibrarySortCriteria::DateModified));
    sortCombo_->addItem(QStringLiteral("File Size"), static_cast<int>(domain::LibrarySortCriteria::FileSize));
    sortCombo_->addItem(QStringLiteral("Page Count"), static_cast<int>(domain::LibrarySortCriteria::PageCount));
    connect(sortCombo_, &QComboBox::currentIndexChanged, this, &HomeScreen::onSortChanged);
    controls->addWidget(sortCombo_);

    sortDirectionButton_ = new QToolButton(libraryPage_);
    sortDirectionButton_->setCheckable(false);
    sortDirectionButton_->setToolTip(QStringLiteral("Toggle sort direction"));
    connect(sortDirectionButton_, &QToolButton::clicked, this, &HomeScreen::onSortDirectionClicked);
    controls->addWidget(sortDirectionButton_);

    controls->addStretch(1);

    auto* viewGroup = new QButtonGroup(this);
    viewGroup->setExclusive(true);
    gridViewButton_ = new QToolButton(libraryPage_);
    gridViewButton_->setCheckable(true);
    gridViewButton_->setToolTip(QStringLiteral("Grid view"));
    connect(gridViewButton_, &QToolButton::clicked, this, &HomeScreen::onViewModeChanged);
    viewGroup->addButton(gridViewButton_);
    controls->addWidget(gridViewButton_);

    listViewButton_ = new QToolButton(libraryPage_);
    listViewButton_->setCheckable(true);
    listViewButton_->setToolTip(QStringLiteral("List view"));
    connect(listViewButton_, &QToolButton::clicked, this, &HomeScreen::onViewModeChanged);
    viewGroup->addButton(listViewButton_);
    controls->addWidget(listViewButton_);

    foldersButton_ = new QToolButton(libraryPage_);
    foldersButton_->setText(QStringLiteral("Folders"));
    foldersButton_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    foldersButton_->setPopupMode(QToolButton::InstantPopup);
    foldersButton_->setMenu(new QMenu(foldersButton_));
    connect(foldersButton_->menu(), &QMenu::aboutToShow, this, &HomeScreen::rebuildFolderMenu);
    controls->addWidget(foldersButton_);
    root->addLayout(controls);

    view_ = new QListView(libraryPage_);
    view_->setModel(model_ = new LibraryModel(this));
    gridDelegate_ = new LibraryGridDelegate(themeManager_, this);
    listDelegate_ = new LibraryListDelegate(themeManager_, this);
    view_->setItemDelegate(gridDelegate_);
    view_->setSelectionMode(QAbstractItemView::SingleSelection);
    view_->setContextMenuPolicy(Qt::CustomContextMenu);
    view_->setMouseTracking(true);
    view_->setUniformItemSizes(true);
    view_->setWordWrap(false);
    view_->setResizeMode(QListView::Adjust);
    view_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view_->installEventFilter(this);
    connect(view_, &QListView::doubleClicked, this, [this](const QModelIndex& index) {
        openRow(index.row());
    });
    connect(view_, &QListView::customContextMenuRequested, this, &HomeScreen::showContextMenu);
    root->addWidget(view_, 1);

    sortCombo_->blockSignals(true);
    sortCombo_->setCurrentIndex(sortCombo_->findData(
        static_cast<int>(settingsService_->librarySortCriteria())));
    sortCombo_->blockSignals(false);

    model_->setThumbnailDirectory(
        QString::fromStdU16String(libraryService_->thumbnailDirectory().u16string()));

    if (settingsService_->libraryViewMode() == domain::LibraryViewMode::List) {
        listViewButton_->setChecked(true);
    } else {
        gridViewButton_->setChecked(true);
    }
    onViewModeChanged();

    stateStack_->addWidget(libraryPage_);
}

void HomeScreen::applyThemedIcons() {
    const auto& tokens = themeManager_->tokens();
    if (addFolderButton_) addFolderButton_->setIcon(IconProvider::icon(AppIcon::FolderPlus, tokens.primaryText));
    if (rescanButton_) rescanButton_->setIcon(IconProvider::icon(AppIcon::Rotate, tokens.primaryText));
    if (importButton_) importButton_->setIcon(IconProvider::icon(AppIcon::Import, tokens.accentText));
    if (foldersButton_) foldersButton_->setIcon(IconProvider::icon(AppIcon::Folder, tokens.primaryText));
    if (gridViewButton_) gridViewButton_->setIcon(IconProvider::icon(AppIcon::Grid, tokens.primaryText));
    if (listViewButton_) listViewButton_->setIcon(IconProvider::icon(AppIcon::List, tokens.primaryText));
    if (sortDirectionButton_) {
        sortDirectionButton_->setIcon(IconProvider::icon(
            settingsService_->librarySortAscending() ? AppIcon::SortAscending : AppIcon::SortDescending,
            tokens.primaryText));
    }
    if (emptySelectFolderButton_) {
        emptySelectFolderButton_->setIcon(IconProvider::icon(AppIcon::Folder, tokens.accentText));
    }
    if (emptyImportButton_) {
        emptyImportButton_->setIcon(IconProvider::icon(AppIcon::Import, tokens.primaryText));
    }
    if (emptyDescriptionLabel_) {
        emptyDescriptionLabel_->setStyleSheet(
            QStringLiteral("color: %1;").arg(tokens.secondaryText.name()));
    }
}

void HomeScreen::refresh() {
    if (docService_->isEngineAvailable()) {
        engineStatusLabel_->setVisible(false);
    } else {
        engineStatusLabel_->setText(
            QStringLiteral("PDF engine unavailable: %1")
                .arg(QString::fromStdString(docService_->engineStatusMessage())));
        engineStatusLabel_->setVisible(true);
    }

    libraryService_->refreshAvailability();
    reloadLibrary();
    syncWatcher();
    updateState();
}

void HomeScreen::reloadLibrary() {
    if (!model_) return;
    auto entries = libraryService_->allEntries();
    if (entries.has_value()) {
        model_->setEntries(*entries);
    }
    model_->setSort(
        settingsService_->librarySortCriteria(),
        settingsService_->librarySortAscending());
    model_->setThumbnailDirectory(
        QString::fromStdU16String(libraryService_->thumbnailDirectory().u16string()));

    const int count = model_->rowCount();
    int pinnedCount = 0;
    for (const auto& entry : model_->entries()) {
        if (entry.isPinned) ++pinnedCount;
    }
    if (libraryCountLabel_) {
        QString text = formatCount(count);
        if (pinnedCount > 0) text += QStringLiteral("  ·  %1 pinned").arg(pinnedCount);
        libraryCountLabel_->setText(text);
    }
    updateContinueButton();
    if (view_) view_->viewport()->update();
}

void HomeScreen::updateContinueButton() {
    if (!continueButton_) return;
    auto recent = libraryService_->recentDocuments(1);
    if (recent.has_value() && !recent->empty()) {
        const auto& entry = recent->front();
        if (entry.isAvailable) {
            continueFilePath_ = QString::fromStdString(entry.filePath);
            QString label = QString::fromStdString(entry.title.empty() ? entry.fileName : entry.title);
            if (label.size() > 34) label = label.left(31) + QStringLiteral("...");
            continueButton_->setText(QStringLiteral("Continue Reading: %1").arg(label));
            continueButton_->setVisible(true);
            return;
        }
    }
    continueFilePath_.clear();
    continueButton_->setVisible(false);
}

void HomeScreen::updateState() {
    const bool hasDocuments = model_ && model_->rowCount() > 0;
    State next = State::Empty;
    if (scanning_ && (!firstScan_ || !hasDocuments)) {
        next = State::Scanning;
    } else if (hasDocuments) {
        next = State::Library;
    } else {
        next = State::Empty;
    }

    if (next == State::Empty) {
        const auto folders = registeredFolders();
        if (folders.empty()) {
            emptyTitleLabel_->setText(QStringLiteral("Your PDF Library is empty"));
            emptyDescriptionLabel_->setText(
                QStringLiteral("Select a folder to scan for PDF documents, or drag and drop\n"
                               "a PDF file here."));
        } else {
            emptyTitleLabel_->setText(QStringLiteral("No PDF documents found"));
            emptyDescriptionLabel_->setText(
                QStringLiteral("The folders you selected do not contain PDF documents yet.\n"
                               "Add another folder, import a PDF, or rescan."));
        }
    }

    if (state_ != next) {
        state_ = next;
        stateStack_->setCurrentWidget(
            next == State::Scanning ? scanningPage_
                                    : (next == State::Library ? libraryPage_ : emptyPage_));
    }
    if (state_ == State::Library) {
        sortDirectionButton_->setIcon(IconProvider::icon(
            settingsService_->librarySortAscending() ? AppIcon::SortAscending : AppIcon::SortDescending,
            themeManager_->tokens().primaryText));
    }
}

std::vector<std::string> HomeScreen::registeredFolders() const {
    auto folders = libraryService_->indexedFolders();
    if (folders.has_value()) return *folders;
    return settingsService_->indexedFolders();
}

void HomeScreen::startScan(const std::vector<std::string>& folders) {
    if (folders.empty()) {
        updateState();
        return;
    }
    if (scanning_) {
        pendingRescan_ = true;
        return;
    }

    scanning_ = true;
    scanCancel_ = std::make_shared<std::atomic_bool>(false);
    if (watcher_) watcher_->stop();
    if (scanProgress_) {
        scanProgress_->setRange(0, 0);
        scanProgress_->setVisible(true);
    }
    if (scanLabel_) scanLabel_->setText(QStringLiteral("Scanning PDF Library..."));
    if (scanCountLabel_) scanCountLabel_->setText(QStringLiteral("Looking for PDF documents..."));
    if (scanCancelButton_) scanCancelButton_->setEnabled(true);

    std::vector<domain::LibraryEntry> known;
    if (auto entries = libraryService_->allEntries(); entries.has_value()) {
        known = *entries;
    }
    scanWatcher_->setFuture(
        libraryService_->scanFoldersAsync(folders, known, scanCancel_));
    updateState();
}

void HomeScreen::cancelScan() {
    if (scanCancel_) scanCancel_->store(true, std::memory_order_relaxed);
    if (scanCancelButton_) scanCancelButton_->setEnabled(false);
    if (scanLabel_) scanLabel_->setText(QStringLiteral("Stopping scan..."));
}

void HomeScreen::onScanProgress(int discoveredCount, const QString& currentPath) {
    if (!scanCountLabel_) return;
    QString text = discoveredCount == 1
                       ? QStringLiteral("1 PDF document found")
                       : QStringLiteral("%1 PDF documents found").arg(discoveredCount);
    if (!currentPath.isEmpty()) {
        const QFileInfo info(currentPath);
        text += QStringLiteral("\n") + info.fileName();
    }
    scanCountLabel_->setText(text);
    if (scanLabel_ && scanning_ && scanLabel_->text() == QStringLiteral("Scanning PDF Library...")) {
        // Keep the primary label stable; the count provides live feedback.
    }
}

void HomeScreen::onScanFinished() {
    if (!scanWatcher_) return;
    const auto result = scanWatcher_->result();
    libraryService_->synchronizeScanResult(result);

    scanning_ = false;
    firstScan_ = false;
    scanCancel_.reset();
    reloadLibrary();
    syncWatcher();
    updateState();

    if (pendingRescan_) {
        pendingRescan_ = false;
        startScan(registeredFolders());
    }
}

void HomeScreen::syncWatcher() {
    if (!watcher_) return;
    const auto folders = registeredFolders();
    std::vector<std::filesystem::path> roots;
    roots.reserve(folders.size());
    for (const auto& folder : folders) {
        roots.emplace_back(QString::fromStdString(folder).toStdU16String());
    }
    watcher_->setRoots(roots);
    if (roots.empty()) {
        watcher_->stop();
    } else {
        watcher_->start();
    }
}

void HomeScreen::onWatchedPathsChanged(const QStringList&) {
    scheduleReconcileScan();
}

void HomeScreen::onWatchOverflow(const QString&) {
    scheduleReconcileScan();
}

void HomeScreen::scheduleReconcileScan() {
    if (watcherDebounce_ && !watcherDebounce_->isActive()) {
        watcherDebounce_->start();
    }
}

void HomeScreen::onImportClicked() {
    if (!platform_.fileDialog) return;
    const QStringList files = platform_.fileDialog->selectPdfFiles(this);
    if (!files.isEmpty()) {
        importPaths(files, files.size() == 1);
    }
}

void HomeScreen::onAddFolderClicked() {
    addFolderFromDialog();
}

void HomeScreen::showAddFolderDialog() {
    addFolderFromDialog();
}

void HomeScreen::rescanAll() {
    onRescanClicked();
}

void HomeScreen::requestImport() {
    onImportClicked();
}

void HomeScreen::addFolderFromDialog() {
    QString directory;
    if (platform_.fileDialog) {
        directory = platform_.fileDialog->selectFolder(this, QStringLiteral("Select Folder to Scan"));
    }
    if (directory.isEmpty()) return;

    auto res = libraryService_->registerFolder(directory.toStdString());
    if (!res.has_value()) {
        QMessageBox::warning(
            this,
            QStringLiteral("Add Folder"),
            QString::fromStdString(res.error().message));
        return;
    }
    firstScan_ = false;
    reloadLibrary();
    syncWatcher();
    startScan(registeredFolders());
}

void HomeScreen::onRescanClicked() {
    firstScan_ = false;
    startScan(registeredFolders());
}

void HomeScreen::onSortChanged(int index) {
    if (index < 0 || !sortCombo_) return;
    const auto criteria = static_cast<domain::LibrarySortCriteria>(
        sortCombo_->itemData(index).toInt());
    settingsService_->setLibrarySortCriteria(criteria);
    model_->setSort(criteria, settingsService_->librarySortAscending());
}

void HomeScreen::onSortDirectionClicked() {
    const bool ascending = !settingsService_->librarySortAscending();
    settingsService_->setLibrarySortAscending(ascending);
    sortDirectionButton_->setIcon(IconProvider::icon(
        ascending ? AppIcon::SortAscending : AppIcon::SortDescending,
        themeManager_->tokens().primaryText));
    model_->setSort(settingsService_->librarySortCriteria(), ascending);
}

void HomeScreen::onViewModeChanged() {
    const bool listMode = listViewButton_ && listViewButton_->isChecked();
    const auto mode = listMode ? domain::LibraryViewMode::List : domain::LibraryViewMode::Grid;
    settingsService_->setLibraryViewMode(mode);

    if (!view_) return;
    if (listMode) {
        view_->setViewMode(QListView::ListMode);
        view_->setItemDelegate(listDelegate_);
        view_->setGridSize(QSize());
        view_->setSpacing(2);
        view_->setFlow(QListView::TopToBottom);
        view_->setWrapping(false);
    } else {
        view_->setViewMode(QListView::IconMode);
        view_->setItemDelegate(gridDelegate_);
        view_->setGridSize(QSize(198, 272));
        view_->setSpacing(8);
        view_->setFlow(QListView::LeftToRight);
        view_->setWrapping(true);
    }
}

void HomeScreen::rebuildFolderMenu() {
    if (!foldersButton_ || !foldersButton_->menu()) return;
    QMenu* menu = foldersButton_->menu();
    menu->clear();

    const auto folders = registeredFolders();
    for (const auto& folder : folders) {
        const QString path = QString::fromStdString(folder);
        const QFileInfo info(path);
        const QString label = info.fileName().isEmpty() ? path : info.fileName();
        QMenu* submenu = menu->addMenu(
            IconProvider::icon(AppIcon::Folder, themeManager_->tokens().primaryText),
            label);
        submenu->setToolTipsVisible(true);
        submenu->menuAction()->setToolTip(path);
        QAction* open = submenu->addAction(QStringLiteral("Rescan This Folder"));
        connect(open, &QAction::triggered, this, [this, folder]() {
            firstScan_ = false;
            startScan({folder});
        });
        QAction* remove = submenu->addAction(QStringLiteral("Remove From Index"));
        connect(remove, &QAction::triggered, this, [this, path]() { removeFolder(path); });
    }
    if (folders.empty()) {
        QAction* none = menu->addAction(QStringLiteral("No folders registered"));
        none->setEnabled(false);
    }
    menu->addSeparator();
    QAction* add = menu->addAction(
        IconProvider::icon(AppIcon::FolderPlus, themeManager_->tokens().primaryText),
        QStringLiteral("Add Folder..."));
    connect(add, &QAction::triggered, this, &HomeScreen::onAddFolderClicked);
    QAction* rescan = menu->addAction(
        IconProvider::icon(AppIcon::Rotate, themeManager_->tokens().primaryText),
        QStringLiteral("Rescan All Folders"));
    connect(rescan, &QAction::triggered, this, &HomeScreen::onRescanClicked);
}

void HomeScreen::removeFolder(const QString& folder) {
    const auto answer = QMessageBox::question(
        this,
        QStringLiteral("Remove Folder"),
        QStringLiteral("Remove this folder from indexing?\n\n%1\n\n"
                       "Documents already in your Library stay there; no files are deleted.")
            .arg(folder),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) return;

    auto res = libraryService_->unregisterFolder(folder.toStdString());
    if (!res.has_value()) {
        QMessageBox::warning(this, QStringLiteral("Remove Folder"),
                             QString::fromStdString(res.error().message));
        return;
    }
    reloadLibrary();
    syncWatcher();
    updateState();
}

int HomeScreen::selectedRow() const {
    if (!view_) return -1;
    const auto index = view_->currentIndex();
    return index.isValid() ? index.row() : -1;
}

void HomeScreen::openRow(int row) {
    const auto* entry = model_->entryAt(row);
    if (!entry) return;
    emit openFileRequested(QString::fromStdString(entry->filePath));
}

void HomeScreen::showInfoForRow(int row) {
    const auto* entry = model_->entryAt(row);
    if (!entry) return;
    const QString thumb = model_->thumbnailPathFor(*entry);
    DocumentInfoDialog dialog(*entry, thumb, this);
    dialog.exec();
}

void HomeScreen::togglePinForRow(int row) {
    const auto* entry = model_->entryAt(row);
    if (!entry) return;
    const bool pinned = !entry->isPinned;
    auto res = libraryService_->setPinned(entry->documentId, pinned);
    if (!res.has_value()) {
        QMessageBox::warning(this, QStringLiteral("Pin Document"),
                             QString::fromStdString(res.error().message));
        return;
    }
    model_->setPinned(QString::fromStdString(entry->documentId), pinned);
    reloadLibrary();
    updateState();
}

void HomeScreen::removeFromLibraryForRow(int row) {
    const auto* entry = model_->entryAt(row);
    if (!entry) return;
    const QString name = QString::fromStdString(entry->title.empty() ? entry->fileName : entry->title);
    const auto answer = QMessageBox::question(
        this,
        QStringLiteral("Remove From Library"),
        QStringLiteral("Remove \"%1\" from the Library?\n\n"
                       "The PDF file will be kept on disk.").arg(name),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) return;

    auto res = libraryService_->removeDocument(entry->documentId);
    if (!res.has_value()) {
        QMessageBox::warning(this, QStringLiteral("Remove From Library"),
                             QString::fromStdString(res.error().message));
        return;
    }
    model_->removeDocument(QString::fromStdString(entry->documentId));
    reloadLibrary();
    updateState();
}

void HomeScreen::deleteForRow(int row) {
    const auto* entry = model_->entryAt(row);
    if (!entry) return;
    if (!platform_.recycleBin || !platform_.recycleBin->isSupported()) {
        QMessageBox::information(
            this,
            QStringLiteral("Delete Document"),
            QStringLiteral("Moving files to the Recycle Bin is not supported on this platform."));
        return;
    }

    const QString name = QString::fromStdString(entry->title.empty() ? entry->fileName : entry->title);
    const auto answer = QMessageBox::warning(
        this,
        QStringLiteral("Delete Document"),
        QStringLiteral("Move \"%1\" to the Recycle Bin?\n\nThis deletes the PDF file from disk "
                       "and removes it from the Library.").arg(name),
        QMessageBox::Yes | QMessageBox::No,
        QMessageBox::No);
    if (answer != QMessageBox::Yes) return;

    const QString path = QString::fromStdString(entry->filePath);
    const std::string documentId = entry->documentId;
    auto res = platform_.recycleBin->moveToRecycleBin(
        std::filesystem::path(path.toStdU16String()));
    if (!res.has_value()) {
        QMessageBox::critical(this, QStringLiteral("Delete Document"),
                              QString::fromStdString(res.error().message));
        return;
    }
    (void)libraryService_->removeDocument(documentId);
    model_->removeDocument(QString::fromStdString(documentId));
    reloadLibrary();
    updateState();
}

void HomeScreen::showContextMenu(const QPoint& viewportPos) {
    if (!view_) return;
    const QModelIndex index = view_->indexAt(viewportPos);
    if (!index.isValid()) return;
    view_->setCurrentIndex(index);
    const int row = index.row();
    const auto* entry = model_->entryAt(row);
    if (!entry) return;

    QMenu menu(this);
    const auto& tokens = themeManager_->tokens();
    auto addAction = [&](AppIcon icon, const QString& text, auto&& handler) {
        QAction* action = menu.addAction(IconProvider::icon(icon, tokens.primaryText), text);
        connect(action, &QAction::triggered, this, std::forward<decltype(handler)>(handler));
    };

    addAction(AppIcon::Document, QStringLiteral("Open PDF"), [this, row]() { openRow(row); });
    addAction(AppIcon::Info, QStringLiteral("Info"), [this, row]() { showInfoForRow(row); });
    menu.addSeparator();
    addAction(
        AppIcon::Pin,
        entry->isPinned ? QStringLiteral("Unpin") : QStringLiteral("Pin to Top"),
        [this, row]() { togglePinForRow(row); });
    menu.addSeparator();
    addAction(AppIcon::Remove, QStringLiteral("Remove From Library"),
              [this, row]() { removeFromLibraryForRow(row); });
    addAction(AppIcon::Delete, QStringLiteral("Delete..."), [this, row]() { deleteForRow(row); });

    menu.exec(view_->viewport()->mapToGlobal(viewportPos));
}

bool HomeScreen::eventFilter(QObject* watched, QEvent* event) {
    if (watched == view_ && event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        const int row = selectedRow();
        if (key->key() == Qt::Key_Menu ||
            (key->key() == Qt::Key_F10 && (key->modifiers() & Qt::ShiftModifier))) {
            if (row >= 0) {
                const QRect rect = view_->visualRect(view_->model()->index(row, 0));
                showContextMenu(rect.center());
            }
            return true;
        }
        if (key->key() == Qt::Key_Delete && row >= 0) {
            deleteForRow(row);
            return true;
        }
        if (key->key() == Qt::Key_I && (key->modifiers() & Qt::ControlModifier) && row >= 0) {
            showInfoForRow(row);
            return true;
        }
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && row >= 0) {
            openRow(row);
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void HomeScreen::importPaths(const QStringList& paths, bool openFirst) {
    QStringList pdfs;
    QStringList folders;
    QStringList invalid;

    for (const QString& path : paths) {
        const QFileInfo info(path);
        if (info.isDir()) {
            folders << info.absoluteFilePath();
        } else if (info.isFile() && platform::hasPdfExtension(info.fileName())) {
            pdfs << info.absoluteFilePath();
        } else {
            invalid << path;
        }
    }

    for (const QString& folder : folders) {
        (void)libraryService_->registerFolder(folder.toStdString());
    }
    if (!folders.isEmpty()) {
        syncWatcher();
        firstScan_ = false;
        startScan(registeredFolders());
    }

    if (!pdfs.isEmpty()) {
        int index = 0;
        if (openFirst) {
            emit openFileRequested(pdfs.front());
            index = 1;
        }
        for (; index < pdfs.size(); ++index) {
            const auto fsPath = std::filesystem::path(pdfs[index].toStdU16String());
            (void)docService_->openDocument(fsPath);
        }
        reloadLibrary();
        updateState();
    }

    if (!invalid.isEmpty()) {
        QMessageBox::information(
            this,
            QStringLiteral("Unsupported File"),
            QStringLiteral("Only PDF files can be added to the Library:\n\n%1")
                .arg(invalid.join(QStringLiteral("\n"))));
    }
}

void HomeScreen::handleDroppedPaths(const QStringList& paths) {
    importPaths(paths, false);
}

void HomeScreen::dragEnterEvent(QDragEnterEvent* event) {
    if (!event->mimeData()->hasUrls()) return;
    bool acceptable = false;
    QStringList localPaths;
    for (const QUrl& url : event->mimeData()->urls()) {
        if (!url.isLocalFile()) continue;
        const QString path = url.toLocalFile();
        if (isDirectory(path) || platform::hasPdfExtension(path)) {
            acceptable = true;
            localPaths << path;
        }
    }
    if (!acceptable) return;
    event->acceptProposedAction();
    dropOverlay_->setGeometry(rect());
    dropOverlay_->setMessage(
        localPaths.size() == 1 ? QStringLiteral("Drop to add this PDF to your Library")
                               : QStringLiteral("Drop to add these files to your Library"));
    dropOverlay_->raise();
    dropOverlay_->show();
}

void HomeScreen::dragMoveEvent(QDragMoveEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void HomeScreen::dragLeaveEvent(QDragLeaveEvent*) {
    dropOverlay_->hide();
}

void HomeScreen::dropEvent(QDropEvent* event) {
    dropOverlay_->hide();
    QStringList paths;
    for (const QUrl& url : event->mimeData()->urls()) {
        if (url.isLocalFile()) paths << url.toLocalFile();
    }
    event->acceptProposedAction();
    if (!paths.isEmpty()) {
        importPaths(paths, false);
    }
}

} // namespace openpdf::ui
