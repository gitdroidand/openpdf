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
#include <algorithm>
#include <cmath>
#include <functional>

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
    auto cache = renderCache;
    auto scheduler = renderScheduler;
    canvas_ = new DocumentCanvas(std::move(renderCache), std::move(renderScheduler), this);
    pageModel_ = new PageListModel(std::move(cache), std::move(scheduler), this);
    session_ = new ReaderSession(docService_, this);
    searchController_ = new SearchController(this);

    connect(session_, &ReaderSession::saveFailed, this, [this](const QString& message) {
        if (statusLabel_) statusLabel_->setText(message);
    });

    setupUi();
}

ReaderView::~ReaderView() {
    if (!documentId_.empty()) {
        saveCurrentPosition();
    }
    if (searchController_) {
        searchController_->cancel();
    }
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

    viewCombo_ = new QComboBox(this);
    viewCombo_->addItem("Continuous", static_cast<int>(core::ViewMode::Continuous));
    viewCombo_->addItem("Single Page", static_cast<int>(core::ViewMode::SinglePage));
    viewCombo_->addItem("Two Page", static_cast<int>(core::ViewMode::TwoPage));
    viewCombo_->addItem("Cover Page", static_cast<int>(core::ViewMode::CoverPage));
    connect(viewCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx < 0) return;
        const auto mode = static_cast<core::ViewMode>(viewCombo_->itemData(idx).toInt());
        canvas_->setViewMode(mode);
        modeLabel_->setText(viewCombo_->currentText());
        scheduleSave();
    });
    tbLayout->addWidget(viewCombo_);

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

    backgroundCombo_ = new QComboBox(this);
    backgroundCombo_->addItem("Light", static_cast<int>(core::ReadingBackground::Light));
    backgroundCombo_->addItem("Sepia", static_cast<int>(core::ReadingBackground::Sepia));
    backgroundCombo_->addItem("Dark", static_cast<int>(core::ReadingBackground::Dark));
    connect(backgroundCombo_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int idx) {
        if (idx < 0) return;
        const auto bg = static_cast<core::ReadingBackground>(backgroundCombo_->itemData(idx).toInt());
        canvas_->setReadingBackground(bg);
        settingsService_->setReadingBackground(bg);
        scheduleSave();
    });
    tbLayout->addWidget(backgroundCombo_);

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

    pagesView_ = new QListView(this);
    pagesView_->setModel(pageModel_);
    pagesView_->setUniformItemSizes(false);
    pagesView_->setIconSize(QSize(96, 124));
    pagesView_->setSpacing(2);
    connect(pagesView_, &QListView::clicked, this, [this](const QModelIndex& index) {
        if (!index.isValid()) return;
        canvas_->goToPage(index.row());
    });
    connect(pagesView_, &QListView::activated, this, [this](const QModelIndex& index) {
        if (!index.isValid()) return;
        canvas_->goToPage(index.row());
    });
    connect(pageModel_, &PageListModel::thumbnailLoaded, this, [this](int) {
        // The view repaints itself when the model emits dataChanged.
    });
    leftStack_->addWidget(pagesView_);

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
    searchLayout->setSpacing(4);
    searchInput_ = new QLineEdit(searchWidget);
    searchInput_->setPlaceholderText("Search text...");
    connect(searchInput_, &QLineEdit::returnPressed, this, &ReaderView::onSearchTriggered);

    auto* searchOptions = new QHBoxLayout();
    searchOptions->setContentsMargins(0, 0, 0, 0);
    caseSensitiveCheck_ = new QCheckBox("Aa", searchWidget);
    caseSensitiveCheck_->setToolTip("Case sensitive");
    wholeWordCheck_ = new QCheckBox("Word", searchWidget);
    wholeWordCheck_->setToolTip("Whole word");
    auto* prevMatchBtn = new QToolButton(searchWidget);
    prevMatchBtn->setText(QStringLiteral("\u25B2"));
    prevMatchBtn->setToolTip("Previous match");
    connect(prevMatchBtn, &QToolButton::clicked, this, &ReaderView::onPreviousMatch);
    auto* nextMatchBtn = new QToolButton(searchWidget);
    nextMatchBtn->setText(QStringLiteral("\u25BC"));
    nextMatchBtn->setToolTip("Next match");
    connect(nextMatchBtn, &QToolButton::clicked, this, &ReaderView::onNextMatch);
    searchOptions->addWidget(caseSensitiveCheck_);
    searchOptions->addWidget(wholeWordCheck_);
    searchOptions->addStretch();
    searchOptions->addWidget(prevMatchBtn);
    searchOptions->addWidget(nextMatchBtn);
    searchLayout->addLayout(searchOptions);

    searchSummaryLabel_ = new QLabel("0 results", searchWidget);
    searchResultsList_ = new QListWidget(searchWidget);
    connect(searchResultsList_, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        showSearchResult(searchResultsList_->row(item));
    });
    searchLayout->addWidget(searchSummaryLabel_);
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
        scheduleSave();
    });
    connect(canvas_, &DocumentCanvas::zoomChanged, this, [this](double zoom) {
        zoomLabel_->setText(QString::number(static_cast<int>(std::round(zoom * 100.0))) + "%");
        scheduleSave();
    });
    connect(canvas_, &DocumentCanvas::viewStateChanged, this, &ReaderView::scheduleSave);

    connect(searchController_, &SearchController::resultsBatch, this, &ReaderView::appendSearchResults);
    connect(searchController_, &SearchController::failed, this, [this](const QString& message) {
        searchSummaryLabel_->setText(message);
        statusLabel_->setText(message);
    });
    connect(searchController_, &SearchController::finished, this, [this](int total, bool cancelled) {
        searchSummaryLabel_->setText(
            cancelled ? QStringLiteral("Search cancelled")
                      : QStringLiteral("%1 matches").arg(total));
        statusLabel_->setText(searchSummaryLabel_->text());
        if (!cancelled && total > 0 && currentMatch_ < 0) {
            showSearchResult(0);
        }
    });
}

void ReaderView::loadSession(const application::OpenedDocumentSession& session) {
    loadingSession_ = true;
    documentId_ = session.documentId;
    filePath_ = session.filePath;
    document_ = session.document;

    session_->begin(documentId_);

    const auto meta = document_->metadata();
    const QString displayTitle = meta.title.empty()
        ? QFileInfo(QString::fromStdString(filePath_.string())).fileName()
        : QString::fromStdString(meta.title);
    titleLabel_->setText(displayTitle);

    const int count = document_->pageCount();
    std::vector<core::SizeF> pageSizes;
    if (count > 0) {
        auto loadedPageSizes = document_->pageSizes();
        if (loadedPageSizes.has_value() && static_cast<int>(loadedPageSizes->size()) == count) {
            pageSizes = std::move(*loadedPageSizes);
        } else {
            pageSizes.assign(static_cast<std::size_t>(count), core::SizeF{612.0, 792.0});
        }
    }
    canvas_->setDocument(documentId_, document_, pageSizes);
    pageModel_->setDocument(documentId_, document_, std::move(pageSizes));
    searchController_->setDocument(document_);
    pageSpin_->setMaximum(std::max(1, count));
    pageTotalLabel_->setText("/ " + QString::number(count));

    restoreReadingState(session.lastPosition);

    populateOutline();
    populateBookmarks();
    populateAttachments();
    populateInspector();
    loadingSession_ = false;
}

void ReaderView::restoreReadingState(const std::optional<domain::ReadingPosition>& position) {
    const auto background = position.has_value()
        ? position->background
        : settingsService_->readingBackground();
    canvas_->setReadingBackground(background);
    setReadingBackgroundSelection(background);

    if (!position.has_value()) {
        return;
    }

    canvas_->setViewMode(position->viewMode);
    canvas_->setZoomMode(position->zoomMode);
    if (position->zoomMode == core::ZoomMode::Custom) {
        canvas_->setZoomFactor(position->zoomFactor);
    }
    canvas_->setRotation(position->rotation);
    canvas_->goToPage(position->pageIndex);
    if (position->scrollOffsetY > 0.0) {
        canvas_->restoreScrollOffset(position->scrollOffsetY);
    }

    const int index = viewCombo_->findData(static_cast<int>(position->viewMode));
    if (index >= 0) {
        viewCombo_->blockSignals(true);
        viewCombo_->setCurrentIndex(index);
        viewCombo_->blockSignals(false);
        modeLabel_->setText(viewCombo_->currentText());
    }
}

void ReaderView::setReadingBackgroundSelection(core::ReadingBackground background) {
    const int index = backgroundCombo_->findData(static_cast<int>(background));
    if (index < 0) return;
    backgroundCombo_->blockSignals(true);
    backgroundCombo_->setCurrentIndex(index);
    backgroundCombo_->blockSignals(false);
}

domain::ReadingPosition ReaderView::currentPosition() const {
    domain::ReadingPosition position;
    position.documentId = documentId_;
    position.pageIndex = canvas_->currentPage();
    position.scrollOffsetY = static_cast<double>(canvas_->scrollOffsetY());
    position.zoomFactor = canvas_->effectiveZoom();
    position.zoomMode = canvas_->zoomMode();
    position.viewMode = canvas_->viewMode();
    position.rotation = canvas_->rotation();
    position.background = canvas_->readingBackground();
    position.updatedAtEpochMs = QDateTime::currentMSecsSinceEpoch();
    return position;
}

void ReaderView::scheduleSave() {
    if (loadingSession_ || documentId_.empty() || !document_) return;
    session_->schedule(currentPosition());
}

void ReaderView::saveCurrentPosition() {
    if (documentId_.empty() || !document_) return;
    session_->saveNow(currentPosition());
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
    domain::Bookmark bookmark;
    bookmark.id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    bookmark.documentId = documentId_;
    bookmark.pageIndex = canvas_->currentPage();
    bookmark.title = "Page " + std::to_string(bookmark.pageIndex + 1);
    bookmark.createdAtEpochMs = QDateTime::currentMSecsSinceEpoch();
    (void)docService_->addBookmark(bookmark);
    populateBookmarks();
}

void ReaderView::onSearchTriggered() {
    clearSearchResults();
    if (!document_) return;
    const QString query = searchInput_->text().trimmed();
    if (query.isEmpty()) return;

    statusLabel_->setText("Searching...");
    searchSummaryLabel_->setText("Searching...");
    searchController_->start(
        query,
        caseSensitiveCheck_->isChecked(),
        wholeWordCheck_->isChecked());
}

void ReaderView::clearSearchResults() {
    searchResultsList_->clear();
    searchResults_.clear();
    currentMatch_ = -1;
    canvas_->clearSearchHighlights();
    if (searchSummaryLabel_) {
        searchSummaryLabel_->setText("0 results");
    }
}

void ReaderView::appendSearchResults(const std::vector<domain::SearchResult>& results) {
    constexpr std::size_t kMaxVisibleResults = 5000;
    for (const auto& result : results) {
        if (searchResults_.size() >= kMaxVisibleResults) break;
        searchResults_.push_back(result);
        const QString snippet = result.contextSnippet.empty()
            ? QString::fromStdString(result.matchText)
            : QString::fromStdString(result.contextSnippet);
        auto* item = new QListWidgetItem(
            QStringLiteral("Page %1: %2").arg(result.pageIndex + 1).arg(snippet),
            searchResultsList_);
        item->setData(Qt::UserRole, static_cast<int>(searchResults_.size() - 1));
    }
    searchSummaryLabel_->setText(QStringLiteral("%1 matches").arg(static_cast<int>(searchResults_.size())));
}

void ReaderView::showSearchResult(int index) {
    if (index < 0 || index >= static_cast<int>(searchResults_.size())) return;
    currentMatch_ = index;
    const auto& result = searchResults_[static_cast<std::size_t>(index)];
    canvas_->goToPage(result.pageIndex);
    canvas_->setSearchHighlights(result.pageIndex, result.boundingBoxes);
    searchResultsList_->setCurrentRow(index);
    if (auto* item = searchResultsList_->item(index); item) {
        searchResultsList_->scrollToItem(item);
    }
    statusLabel_->setText(
        QStringLiteral("Match %1 of %2").arg(index + 1).arg(searchResults_.size()));
}

void ReaderView::onNextMatch() {
    if (searchResults_.empty()) return;
    showSearchResult((currentMatch_ + 1) % static_cast<int>(searchResults_.size()));
}

void ReaderView::onPreviousMatch() {
    if (searchResults_.empty()) return;
    const int count = static_cast<int>(searchResults_.size());
    showSearchResult((currentMatch_ <= 0) ? count - 1 : currentMatch_ - 1);
}

void ReaderView::populateOutline() {
    outlineTree_->clear();
    if (!document_) return;
    auto result = document_->outline();
    if (!result.has_value()) return;

    std::function<void(QTreeWidgetItem*, const std::vector<domain::OutlineItem>&)> appendItems;
    appendItems = [&](QTreeWidgetItem* parent, const std::vector<domain::OutlineItem>& items) {
        for (const auto& outline : items) {
            auto* item = parent
                ? new QTreeWidgetItem(parent, QStringList(QString::fromStdString(outline.title)))
                : new QTreeWidgetItem(outlineTree_, QStringList(QString::fromStdString(outline.title)));
            item->setData(0, Qt::UserRole, outline.pageIndex);
            appendItems(item, outline.children);
        }
    };
    appendItems(nullptr, *result);
}

void ReaderView::populateBookmarks() {
    bookmarksList_->clear();
    if (documentId_.empty()) return;
    auto result = docService_->bookmarksFor(documentId_);
    if (!result.has_value()) return;
    for (const auto& bookmark : *result) {
        auto* item = new QListWidgetItem(
            QString::fromStdString(bookmark.title), bookmarksList_);
        item->setData(Qt::UserRole, bookmark.pageIndex);
    }
}

void ReaderView::populateAttachments() {
    attachmentsList_->clear();
    if (!document_) return;
    auto result = document_->attachments();
    if (!result.has_value()) return;
    for (const auto& attachment : *result) {
        new QListWidgetItem(QString::fromStdString(attachment.name), attachmentsList_);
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
