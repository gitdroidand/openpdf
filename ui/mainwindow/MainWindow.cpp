#include "mainwindow/MainWindow.hpp"
#include "icons/IconProvider.hpp"
#include "openpdf/platform/CommandLine.hpp"
#include "reader/ReaderView.hpp"
#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QShortcut>
#include <QTabBar>
#include <QToolButton>
#include <QUrl>

namespace openpdf::ui {

MainWindow::MainWindow(
    std::shared_ptr<application::DocumentService> docService,
    std::shared_ptr<workspace::LibraryService> libraryService,
    std::shared_ptr<infrastructure::SettingsService> settingsService,
    std::shared_ptr<rendering::RenderCache> renderCache,
    std::shared_ptr<rendering::RenderScheduler> renderScheduler,
    ThemeManager* themeManager,
    platform::PlatformServices platform,
    QWidget* parent)
    : QMainWindow(parent)
    , docService_(std::move(docService))
    , libraryService_(std::move(libraryService))
    , settingsService_(std::move(settingsService))
    , renderCache_(std::move(renderCache))
    , renderScheduler_(std::move(renderScheduler))
    , themeManager_(themeManager)
    , platform_(std::move(platform)) {
    setWindowTitle(QStringLiteral("OpenPDF Suite"));
    resize(1280, 820);
    setAcceptDrops(true);

    setupUi();
    setupMenus();
    setupShortcuts();

    connect(themeManager_, &ThemeManager::themeChanged, this, &MainWindow::onThemeChanged);
    themeManager_->setTheme(settingsService_->themeMode());
    onThemeChanged(themeManager_->currentTheme());
}

void MainWindow::setupUi() {
    tabs_ = new QTabWidget(this);
    tabs_->setTabsClosable(true);
    tabs_->setMovable(true);
    connect(tabs_, &QTabWidget::tabCloseRequested, this, &MainWindow::onTabCloseRequested);

    homeScreen_ = new HomeScreen(
        docService_,
        libraryService_,
        settingsService_,
        themeManager_,
        platform_,
        this);
    connect(homeScreen_, &HomeScreen::openFileRequested, this, &MainWindow::openFile);
    tabs_->addTab(homeScreen_, QStringLiteral("Home"));

    // Home tab is not closable
    if (auto* btn = tabs_->tabBar()->tabButton(0, QTabBar::RightSide)) {
        btn->hide();
    }

    auto* themeBtn = new QToolButton(this);
    themeBtn->setIcon(IconProvider::icon(AppIcon::Theme, themeManager_->tokens().primaryText));
    themeBtn->setToolTip(QStringLiteral("Toggle Light / Dark Theme"));
    connect(themeBtn, &QToolButton::clicked, themeManager_, &ThemeManager::toggleTheme);
    tabs_->setCornerWidget(themeBtn, Qt::TopRightCorner);

    setCentralWidget(tabs_);
}

void MainWindow::setupMenus() {
    auto* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));

    auto* openAction = fileMenu->addAction(
        IconProvider::icon(AppIcon::Import, themeManager_->tokens().primaryText),
        QStringLiteral("Open PDF..."));
    openAction->setShortcut(QKeySequence::Open);
    connect(openAction, &QAction::triggered, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(
            this, QStringLiteral("Open PDF"), QString(), QStringLiteral("PDF Files (*.pdf)"));
        if (!path.isEmpty()) openFile(path);
    });

    auto* importAction = fileMenu->addAction(QStringLiteral("Import PDF Documents..."));
    connect(importAction, &QAction::triggered, this, [this]() {
        if (homeScreen_) homeScreen_->requestImport();
    });

    fileMenu->addSeparator();
    auto* exitAction = fileMenu->addAction(QStringLiteral("Exit"));
    exitAction->setShortcut(QKeySequence::Quit);
    connect(exitAction, &QAction::triggered, this, &QWidget::close);

    auto* libraryMenu = menuBar()->addMenu(QStringLiteral("&Library"));
    auto* addFolderAction = libraryMenu->addAction(QStringLiteral("Add Folder to Scan..."));
    connect(addFolderAction, &QAction::triggered, this, [this]() {
        if (homeScreen_) homeScreen_->showAddFolderDialog();
    });
    auto* rescanAction = libraryMenu->addAction(QStringLiteral("Rescan Registered Folders"));
    rescanAction->setShortcut(QKeySequence(QStringLiteral("F5")));
    connect(rescanAction, &QAction::triggered, this, [this]() {
        if (homeScreen_) homeScreen_->rescanAll();
    });
    libraryMenu->addSeparator();
    auto* registerAction = libraryMenu->addAction(QStringLiteral("Register as PDF Application"));
    registerAction->setToolTip(
        QStringLiteral("Adds OpenPDF Suite to the Windows \"Open With\" list without "
                       "changing your default PDF application."));
    connect(registerAction, &QAction::triggered, this, &MainWindow::registerPdfHandler);

    auto* viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    auto* themeAction = viewMenu->addAction(QStringLiteral("Toggle Light / Dark Theme"));
    connect(themeAction, &QAction::triggered, themeManager_, &ThemeManager::toggleTheme);
}

void MainWindow::setupShortcuts() {
    auto* findSc = new QShortcut(QKeySequence::Find, this);
    connect(findSc, &QShortcut::activated, this, [this]() {
        if (auto* reader = qobject_cast<ReaderView*>(tabs_->currentWidget())) {
            reader->focusSearch();
        }
    });

    auto* escSc = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    connect(escSc, &QShortcut::activated, this, [this]() {
        if (isFullScreen()) {
            showNormal();
        }
    });
}

void MainWindow::openFile(const QString& filePath) {
    const QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile()) {
        QMessageBox::warning(this, QStringLiteral("Open PDF"),
                             QStringLiteral("File not found:\n") + filePath);
        return;
    }

    const QString canonical = fi.canonicalFilePath().isEmpty() ? fi.absoluteFilePath()
                                                               : fi.canonicalFilePath();
    for (int i = 1; i < tabs_->count(); ++i) {
        auto* reader = qobject_cast<ReaderView*>(tabs_->widget(i));
        if (!reader) continue;
        const QString readerPath = QString::fromStdU16String(reader->filePath().u16string());
        const QFileInfo readerInfo(readerPath);
        const QString readerCanonical = readerInfo.canonicalFilePath().isEmpty()
                                            ? readerInfo.absoluteFilePath()
                                            : readerInfo.canonicalFilePath();
        if (readerCanonical == canonical) {
            tabs_->setCurrentIndex(i);
            return;
        }
    }

    const auto u16Path = filePath.toStdU16String();
    auto res = docService_->openDocument(std::filesystem::path(u16Path));
    if (!res.has_value()) {
        QMessageBox::warning(
            this,
            QStringLiteral("Cannot Open PDF"),
            QString::fromStdString(res.error().message));
        return;
    }

    auto* reader = new ReaderView(
        docService_,
        settingsService_,
        renderCache_,
        renderScheduler_,
        themeManager_,
        this);
    reader->loadSession(*res);
    connect(reader, &ReaderView::homeRequested, this, [this]() {
        tabs_->setCurrentIndex(0);
        homeScreen_->refresh();
    });
    connect(reader, &ReaderView::fullscreenToggleRequested, this, [this]() {
        if (isFullScreen()) showNormal();
        else showFullScreen();
    });

    const int idx = tabs_->addTab(reader, fi.fileName());
    tabs_->setCurrentIndex(idx);
    homeScreen_->refresh();
}

void MainWindow::openFiles(const QStringList& filePaths) {
    for (const QString& path : filePaths) {
        openFile(path);
    }
    if (!filePaths.isEmpty()) {
        raise();
        activateWindow();
    }
}

void MainWindow::registerPdfHandler() {
    if (!platform_.fileAssociation || !platform_.fileAssociation->isSupported()) {
        QMessageBox::information(
            this,
            QStringLiteral("Register as PDF Application"),
            QStringLiteral("PDF application registration is not available on this platform."));
        return;
    }

    const QString exe = QCoreApplication::applicationFilePath();
    auto res = platform_.fileAssociation->registerForCurrentUser(
        std::filesystem::path(exe.toStdU16String()));
    if (!res.has_value()) {
        QMessageBox::warning(
            this,
            QStringLiteral("Register as PDF Application"),
            QString::fromStdString(res.error().message));
        return;
    }
    settingsService_->setPdfHandlerRegistrationAttempted(true);
    QMessageBox::information(
        this,
        QStringLiteral("Register as PDF Application"),
        QStringLiteral("OpenPDF Suite is now available in the Windows \"Open With\" menu.\n\n"
                       "Your default PDF application was not changed."));
}

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    QStringList pdfs;
    QStringList allLocal;
    for (const QUrl& url : event->mimeData()->urls()) {
        if (!url.isLocalFile()) continue;
        const QString local = url.toLocalFile();
        allLocal << local;
        if (platform::hasPdfExtension(local)) pdfs << local;
    }

    if (tabs_ && tabs_->currentIndex() == 0 && homeScreen_) {
        event->acceptProposedAction();
        homeScreen_->handleDroppedPaths(allLocal);
        return;
    }

    for (const QString& local : allLocal) {
        if (platform::hasPdfExtension(local)) {
            openFile(local);
        } else {
            QMessageBox::information(
                this,
                QStringLiteral("Unsupported File"),
                QStringLiteral("Only PDF files are supported:\n") + local);
        }
    }
    event->acceptProposedAction();
}

void MainWindow::onTabCloseRequested(int index) {
    if (index == 0) return;
    if (auto* reader = qobject_cast<ReaderView*>(tabs_->widget(index))) {
        reader->saveCurrentPosition();
    }
    QWidget* w = tabs_->widget(index);
    tabs_->removeTab(index);
    delete w;
}

void MainWindow::onThemeChanged(core::ThemeMode mode) {
    settingsService_->setThemeMode(mode);
    qApp->setStyleSheet(themeManager_->buildStylesheet());
    if (homeScreen_) homeScreen_->refresh();
}

void MainWindow::closeEvent(QCloseEvent* event) {
    for (int i = 1; i < tabs_->count(); ++i) {
        if (auto* reader = qobject_cast<ReaderView*>(tabs_->widget(i))) {
            reader->saveCurrentPosition();
        }
    }
    QMainWindow::closeEvent(event);
}

} // namespace openpdf::ui
