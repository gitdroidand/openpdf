#include "reader/ReaderView.hpp"
#include "icons/IconProvider.hpp"
#include <QDateTime>
#include <QEasingCurve>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <cmath>

namespace openpdf::ui {

ReaderView::ReaderView(
    std::shared_ptr<application::DocumentService> docService,
    std::shared_ptr<infrastructure::SettingsService> settingsService,
    std::shared_ptr<rendering::RenderCache> renderCache,
    std::shared_ptr<rendering::RenderScheduler> renderScheduler,
    ThemeManager* themeManager,
    QWidget* parent)
    : QWidget(parent)
    , docService_(std::move(docService))
    , settingsService_(std::move(settingsService))
    , themeManager_(themeManager) {
    canvas_ = new DocumentCanvas(std::move(renderCache), std::move(renderScheduler), this);
    setupUi();
}

void ReaderView::setupUi() {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    const QColor iconColor = themeManager_->tokens().primaryText;

    // A. Top Toolbar
    auto* toolbar = new QFrame(this);
    toolbar->setObjectName("PanelSurface");
    auto* tbLayout = new QHBoxLayout(toolbar);
    tbLayout->setContentsMargins(10, 6, 10, 6);
    tbLayout->setSpacing(6);

    auto* homeBtn = new QToolButton(this);
    homeBtn->setIcon(IconProvider::icon(AppIcon::Home, iconColor));
    homeBtn->setToolTip("Back to Home");
    connect(homeBtn, &QToolButton::clicked, this, &ReaderView::homeRequested);
    tbLayout->addWidget(homeBtn);

    auto* leftToggle = new QToolButton(this);
    leftToggle->setIcon(IconProvider::icon(AppIcon::PanelLeft, iconColor));
    leftToggle->setToolTip("Toggle Navigation Panel");
    leftToggle->setCheckable(true);
    leftToggle->setChecked(settingsService_->leftPanelVisible());
    connect(leftToggle, &QToolButton::toggled, this, &ReaderView::setLeftPanelVisible);
    tbLayout->addWidget(leftToggle);

    titleLabel_ = new QLabel("Untitled", this);
    titleLabel_->setStyleSheet("font-weight: 600; padding: 0 8px;");
    tbLayout->addWidget(titleLabel_, 1);

    auto* viewCombo = new QComboBox(this);
    viewCombo->addItem("Continuous", static_cast<int>(core::ViewMode::Continuous));
    viewCombo->addItem("Single Page", static_cast<int>(core::ViewMode::SinglePage));
    viewCombo->addItem("Two Page", static_cast<int>(core::ViewMode::TwoPage));
    connect(viewCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, viewCombo](int idx) {
        const auto mode = static_cast<core::ViewMode>(viewCombo->itemData(idx).toInt());
        canvas_->setViewMode(mode);
        modeLabel_->setText(viewCombo->currentText());
    });
    tbLayout->addWidget(viewCombo);

    auto* zoomOutBtn = new QToolButton(this);
    zoomOutBtn->setIcon(IconProvider::icon(AppIcon::ZoomOut, iconColor));
    zoomOutBtn->setToolTip("Zoom Out");
    connect(zoomOutBtn, &QToolButton::clicked, canvas_, &DocumentCanvas::zoomOut);
    tbLayout->addWidget(zoomOutBtn);

    auto* zoomInBtn = new QToolButton(this);
    zoomInBtn->setIcon(IconProvider::icon(AppIcon::ZoomIn, iconColor));
    zoomInBtn->setToolTip("Zoom In");
    connect(zoomInBtn, &QToolButton::clicked, canvas_, &DocumentCanvas::zoomIn);
    tbLayout->addWidget(zoomInBtn);

    auto* fitWidthBtn = new QToolButton(this);
    fitWidthBtn->setIcon(IconProvider::icon(AppIcon::FitWidth, iconColor));
    fitWidthBtn->setToolTip("Fit Width");
    connect(fitWidthBtn, &QToolButton::clicked, this, [this]() { canvas_->setZoomMode(core::ZoomMode::FitWidth); });
    tbLayout->addWidget(fitWidthBtn);

    auto* fitPageBtn = new QToolButton(this);
    fitPageBtn->setIcon(IconProvider::icon(AppIcon::FitPage, iconColor));
    fitPageBtn->setToolTip("Fit Page");
    connect(fitPageBtn, &QToolButton::clicked, this, [this]() { canvas_->setZoomMode(core::ZoomMode::FitPage); });
    tbLayout->addWidget(fitPageBtn);

    auto* rotateBtn = new QToolButton(this);
    rotateBtn->setIcon(IconProvider::icon(AppIcon::Rotate, iconColor));
    rotateBtn->setToolTip("Rotate 90 deg");
    connect(rotateBtn, &QToolButton::clicked, canvas_, &DocumentCanvas::rotateClockwise);
    tbLayout->addWidget(rotateBtn);

    auto* bgCombo = new QComboBox(this);
    bgCombo->addItem("Light", static_cast<int>(core::ReadingBackground::Light));
    bgCombo->addItem("Sepia", static_cast<int>(core::ReadingBackground::Sepia));
    bgCombo->addItem("Dark", static_cast<int>(core::ReadingBackground::Dark));
    connect(bgCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, bgCombo](int idx) {
        const auto bg = static_cast<core::ReadingBackground>(bgCombo->itemData(idx).toInt());
        canvas_->setReadingBackground(bg);
        settingsService_->setReadingBackground(bg);
    });
    tbLayout->addWidget(bgCombo);

    auto* bookmarkBtn = new QToolButton(this);
    bookmarkBtn->setIcon(IconProvider::icon(AppIcon::Bookmark, iconColor));
    bookmarkBtn->setToolTip("Add Bookmark");
    connect(bookmarkBtn, &QToolButton::clicked, this, &ReaderView::onAddBookmark);
    tbLayout->addWidget(bookmarkBtn);

    auto* fsBtn = new QToolButton(this);
    fsBtn->setIcon(IconProvider::icon(AppIcon::Fullscreen, iconColor));
    fsBtn->setToolTip("Toggle Fullscreen");
    connect(fsBtn, &QToolButton::clicked, this, &ReaderView::fullscreenToggleRequested);
    tbLayout->addWidget(fsBtn);

    auto* rightToggle = new QToolButton(this);
    rightToggle->setIcon(IconProvider::icon(AppIcon::PanelRight, iconColor));
    rightToggle->setToolTip("Toggle Inspector");
    rightToggle->setCheckable(true);
    rightToggle->setChecked(settingsService_->rightPanelVisible());
    connect(rightToggle, &QToolButton::toggled, this, &ReaderView::setRightPanelVisible);
    tbLayout->addWidget(rightToggle);

    root->addWidget(toolbar);

    // Middle area: Left Rail + Left Panel + Canvas + Right Inspector
    auto* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    // B. Left Navigation Rail
    auto* rail = new QFrame(this);
    rail->setObjectName("PanelSurface");
    rail->setFixedWidth(44);
    auto* railLayout = new QVBoxLayout(rail);
    railLayout->setContentsMargins(4, 8, 4, 8);
    railLayout->setSpacing(6);

    leftStack_ = new QStackedWidget(this);
    auto addRailBtn = [&](AppIcon ic, const QString& tip, int stackIdx) {
        auto* btn = new QToolButton(rail);
        btn->setIcon(IconProvider::icon(ic, iconColor));
        btn->setToolTip(tip);
        btn->setFixedSize(34, 34);
        connect(btn, &QToolButton::clicked, this, [this, stackIdx]() {
            leftStack_->setCurrentIndex(stackIdx);
            setLeftPanelVisible(true);
        });
        railLayout->addWidget(btn);
    };

    addRailBtn(AppIcon::Pages, "Pages", 0);
    addRailBtn(AppIcon::Outline, "Outline", 1);
    addRailBtn(AppIcon::Bookmark, "Bookmarks", 2);
    addRailBtn(AppIcon::Search, "Search", 3);
    addRailBtn(AppIcon::Attachments, "Attachments", 4);
    railLayout->addStretch();
    body->addWidget(rail);

    // C. Left Navigation Panel
    leftPanelContainer_ = new QFrame(this);
    leftPanelContainer_->setObjectName("PanelSurface");
    leftPanelContainer_->setFixedWidth(240);
    auto* leftLayout = new QVBoxLayout(leftPanelContainer_);
    leftLayout->setContentsMargins(8, 8, 8, 8);

    pagesList_ = new QListWidget(this);
    connect(pagesList_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        canvas_->goToPage(item->data(Qt::UserRole).toInt());
    });
    leftStack_->addWidget(pagesList_);

    outlineTree_ = new QTreeWidget(this);
    outlineTree_->setHeaderHidden(true);
    connect(outlineTree_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* item, int) {
        const int page = item->data(0, Qt::UserRole).toInt();
        if (page >= 0) canvas_->goToPage(page);
    });
    leftStack_->addWidget(outlineTree_);

    bookmarksList_ = new QListWidget(this);
    connect(bookmarksList_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        canvas_->goToPage(item->data(Qt::UserRole).toInt());
    });
    leftStack_->addWidget(bookmarksList_);

    auto* searchWidget = new QWidget(this);
    auto* searchLayout = new QVBoxLayout(searchWidget);
    searchLayout->setContentsMargins(0, 0, 0, 0);
    searchInput_ = new QLineEdit(searchWidget);
    searchInput_->setPlaceholderText("Search text...");
    connect(searchInput_, &QLineEdit::returnPressed, this, &ReaderView::onSearchTriggered);
    searchResultsList_ = new QListWidget(searchWidget);
    connect(searchResultsList_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        canvas_->goToPage(item->data(Qt::UserRole).toInt());
    });
    searchLayout->addWidget(searchInput_);
    searchLayout->addWidget(searchResultsList_, 1);
    leftStack_->addWidget(searchWidget);

    attachmentsList_ = new QListWidget(this);
    leftStack_->addWidget(attachmentsList_);

    leftLayout->addWidget(leftStack_);
    leftPanelContainer_->setVisible(settingsService_->leftPanelVisible());
    body->addWidget(leftPanelContainer_);

    // D. Document Canvas
    body->addWidget(canvas_, 1);

    // E. Right Inspector Panel
    rightInspector_ = new QFrame(this);
    rightInspector_->setObjectName("PanelSurface");
    rightInspector_->setFixedWidth(250);
    auto* inspLayout = new QVBoxLayout(rightInspector_);
    inspLayout->setContentsMargins(12, 12, 12, 12);
    auto* inspTitle = new QLabel("Document Inspector", rightInspector_);
    inspTitle->setStyleSheet("font-weight: 600;");
    inspLayout->addWidget(inspTitle);

    inspectorInfoLabel_ = new QLabel(rightInspector_);
    inspectorInfoLabel_->setWordWrap(true);
    inspectorInfoLabel_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    inspLayout->addWidget(inspectorInfoLabel_, 1);
    rightInspector_->setVisible(settingsService_->rightPanelVisible());
    body->addWidget(rightInspector_);

    root->addLayout(body, 1);

    // F. Bottom Status Bar
    auto* status = new QFrame(this);
    status->setObjectName("PanelSurface");
    auto* stLayout = new QHBoxLayout(status);
    stLayout->setContentsMargins(10, 4, 10, 4);

    pageSpin_ = new QSpinBox(this);
    pageSpin_->setMinimum(1);
    connect(pageSpin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int val) {
        if (val - 1 != canvas_->currentPage()) {
            canvas_->goToPage(val - 1);
        }
    });
    pageTotalLabel_ = new QLabel("/ 0", this);
    zoomLabel_ = new QLabel("100%", this);
    modeLabel_ = new QLabel("Continuous", this);
    statusLabel_ = new QLabel("Ready", this);

    stLayout->addWidget(new QLabel("Page:", this));
    stLayout->addWidget(pageSpin_);
    stLayout->addWidget(pageTotalLabel_);
    stLayout->addSpacing(16);
    stLayout->addWidget(zoomLabel_);
    stLayout->addSpacing(16);
    stLayout->addWidget(modeLabel_);
    stLayout->addStretch();
    stLayout->addWidget(statusLabel_);
    root->addWidget(status);

    connect(canvas_, &DocumentCanvas::currentPageChanged, this, [this](int page) {
        pageSpin_->blockSignals(true);
        pageSpin_->setValue(page + 1);
        pageSpin_->blockSignals(false);
    });
    connect(canvas_, &DocumentCanvas::zoomChanged, this, [this](double zoom) {
        zoomLabel_->setText(QString::number(static_cast<int>(std::round(zoom * 100.0))) + "%");
    });
}

void ReaderView::loadSession(const application::OpenedDocumentSession& session) {
    documentId_ = session.documentId;
    filePath_ = session.filePath;
    document_ = session.document;

    const auto meta = document_->metadata();
    const QString displayTitle = meta.title.empty()
        ? QFileInfo(QString::fromStdString(filePath_.string())).fileName()
        : QString::fromStdString(meta.title);
    titleLabel_->setText(displayTitle);

    canvas_->setDocument(documentId_, document_);
    const int count = document_->pageCount();
    pageSpin_->setMaximum(std::max(1, count));
    pageTotalLabel_->setText("/ " + QString::number(count));

    pagesList_->clear();
    for (int i = 0; i < count; ++i) {
        auto* item = new QListWidgetItem("Page " + QString::number(i + 1), pagesList_);
        item->setData(Qt::UserRole, i);
    }

    if (session.lastPosition.has_value()) {
        canvas_->setViewMode(session.lastPosition->viewMode);
        canvas_->setZoomMode(session.lastPosition->zoomMode);
        if (session.lastPosition->zoomMode == core::ZoomMode::Custom) {
            canvas_->setZoomFactor(session.lastPosition->zoomFactor);
        }
        canvas_->goToPage(session.lastPosition->pageIndex);
    }

    populateOutline();
    populateBookmarks();
    populateAttachments();
    populateInspector();
}

void ReaderView::saveCurrentPosition() {
    if (documentId_.empty() || !document_) return;
    domain::ReadingPosition pos;
    pos.documentId = documentId_;
    pos.pageIndex = canvas_->currentPage();
    pos.zoomFactor = canvas_->effectiveZoom();
    pos.zoomMode = canvas_->zoomMode();
    pos.viewMode = canvas_->viewMode();
    pos.rotation = canvas_->rotation();
    pos.updatedAtEpochMs = QDateTime::currentMSecsSinceEpoch();
    (void)docService_->saveReadingPosition(pos);
}

void ReaderView::focusSearch() {
    leftStack_->setCurrentIndex(3);
    setLeftPanelVisible(true);
    searchInput_->setFocus();
    searchInput_->selectAll();
}

void ReaderView::setLeftPanelVisible(bool visible) {
    settingsService_->setLeftPanelVisible(visible);
    auto* anim = new QPropertyAnimation(leftPanelContainer_, "maximumWidth", this);
    anim->setDuration(150);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    if (visible) {
        leftPanelContainer_->setVisible(true);
        anim->setStartValue(leftPanelContainer_->width());
        anim->setEndValue(240);
    } else {
        anim->setStartValue(leftPanelContainer_->width());
        anim->setEndValue(0);
        connect(anim, &QPropertyAnimation::finished, this, [this]() {
            leftPanelContainer_->setVisible(false);
        });
    }
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void ReaderView::setRightPanelVisible(bool visible) {
    settingsService_->setRightPanelVisible(visible);
    auto* anim = new QPropertyAnimation(rightInspector_, "maximumWidth", this);
    anim->setDuration(150);
    anim->setEasingCurve(QEasingCurve::OutCubic);
    if (visible) {
        rightInspector_->setVisible(true);
        anim->setStartValue(rightInspector_->width());
        anim->setEndValue(250);
    } else {
        anim->setStartValue(rightInspector_->width());
        anim->setEndValue(0);
        connect(anim, &QPropertyAnimation::finished, this, [this]() {
            rightInspector_->setVisible(false);
        });
    }
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}

void ReaderView::onAddBookmark() {
    if (documentId_.empty()) return;
    domain::Bookmark b;
    b.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    b.documentId = documentId_;
    b.pageIndex = canvas_->currentPage();
    b.title = "Page " + std::to_string(b.pageIndex + 1);
    b.createdAtEpochMs = QDateTime::currentMSecsSinceEpoch();
    (void)docService_->addBookmark(b);
    populateBookmarks();
}

void ReaderView::onSearchTriggered() {
    searchResultsList_->clear();
    if (!document_) return;
    const std::string query = searchInput_->text().toStdString();
    if (query.empty()) return;

    auto res = document_->search(query);
    if (!res.has_value()) {
        statusLabel_->setText(QString::fromStdString(res.error().message));
        return;
    }
    for (const auto& r : *res) {
        auto* item = new QListWidgetItem(
            QString("Page %1: %2").arg(r.pageIndex + 1).arg(QString::fromStdString(r.contextSnippet)),
            searchResultsList_);
        item->setData(Qt::UserRole, r.pageIndex);
    }
}

void ReaderView::populateOutline() {
    outlineTree_->clear();
    if (!document_) return;
    auto res = document_->outline();
    if (!res.has_value()) return;
    for (const auto& o : *res) {
        auto* item = new QTreeWidgetItem(outlineTree_, QStringList(QString::fromStdString(o.title)));
        item->setData(0, Qt::UserRole, o.pageIndex);
    }
}

void ReaderView::populateBookmarks() {
    bookmarksList_->clear();
    if (documentId_.empty()) return;
    auto res = docService_->bookmarksFor(documentId_);
    if (!res.has_value()) return;
    for (const auto& b : *res) {
        auto* item = new QListWidgetItem(QString::fromStdString(b.title), bookmarksList_);
        item->setData(Qt::UserRole, b.pageIndex);
    }
}

void ReaderView::populateAttachments() {
    attachmentsList_->clear();
    if (!document_) return;
    auto res = document_->attachments();
    if (!res.has_value()) return;
    for (const auto& a : *res) {
        new QListWidgetItem(QString::fromStdString(a.name), attachmentsList_);
    }
}

void ReaderView::populateInspector() {
    if (!document_) return;
    const auto meta = document_->metadata();
    const QFileInfo fi(QString::fromStdString(filePath_.string()));
    const QString info = QString(
        "File: %1\n"
        "Size: %2 KB\n"
        "Pages: %3\n"
        "Title: %4\n"
        "Author: %5\n"
        "PDF Version: %6")
        .arg(fi.fileName())
        .arg(fi.size() / 1024)
        .arg(meta.pageCount)
        .arg(QString::fromStdString(meta.title))
        .arg(QString::fromStdString(meta.author))
        .arg(QString::fromStdString(meta.pdfVersion));
    inspectorInfoLabel_->setText(info);
}

} // namespace openpdf::ui
