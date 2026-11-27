#include "mainwindow/MainWindow.hpp"
#include "icons/IconProvider.hpp"
#include "reader/ReaderView.hpp"
#include <QApplication>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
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
    QWidget* parent)
    : QMainWindow(parent)
    , docService_(std::move(docService))
    , libraryService_(std::move(libraryService))
    , settingsService_(std::move(settingsService))
    , renderCache_(std::move(renderCache))
    , renderScheduler_(std::move(renderScheduler))
    , themeManager_(themeManager) {
    setWindowTitle("OpenPDF Suite");
    resize(1280, 820);
    setAcceptDrops(true);

    setupUi();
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

    homeScreen_ = new HomeScreen(docService_, libraryService_, settingsService_, themeManager_, this);
    connect(homeScreen_, &HomeScreen::openFileRequested, this, &MainWindow::openFile);
    tabs_->addTab(homeScreen_, "Home");

    // Home tab is not closable
    if (auto* btn = tabs_->tabBar()->tabButton(0, QTabBar::RightSide)) {
        btn->hide();
    }

    auto* themeBtn = new QToolButton(this);
    themeBtn->setIcon(IconProvider::icon(AppIcon::Theme, themeManager_->tokens().primaryText));
    themeBtn->setToolTip("Toggle Light / Dark Theme");
    connect(themeBtn, &QToolButton::clicked, themeManager_, &ThemeManager::toggleTheme);
    tabs_->setCornerWidget(themeBtn, Qt::TopRightCorner);

    setCentralWidget(tabs_);
}

void MainWindow::setupShortcuts() {
    auto* openSc = new QShortcut(QKeySequence::Open, this);
    connect(openSc, &QShortcut::activated, this, [this]() {
        const QString path = QFileDialog::getOpenFileName(this, "Open PDF", QString(), "PDF Files (*.pdf)");
        if (!path.isEmpty()) {
            openFile(path);
        }
    });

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
        QMessageBox::warning(this, "Open PDF", "File not found:\n" + filePath);
        return;
    }

    const auto u16Path = filePath.toStdU16String();
    auto res = docService_->openDocument(std::filesystem::path(u16Path));
    if (!res.has_value()) {
        QMessageBox::warning(
            this,
            "Cannot Open PDF",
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

void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent* event) {
    for (const QUrl& url : event->mimeData()->urls()) {
        if (url.isLocalFile()) {
            const QString local = url.toLocalFile();
            if (local.endsWith(".pdf", Qt::CaseInsensitive)) {
                openFile(local);
            } else {
                QMessageBox::information(this, "Unsupported File", "Only PDF files are supported:\n" + local);
            }
        }
    }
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
