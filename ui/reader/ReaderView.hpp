#pragma once

#include "openpdf/application/DocumentService.hpp"
#include "openpdf/domain/DocumentStructures.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "reader/DocumentCanvas.hpp"
#include "reader/PageListModel.hpp"
#include "reader/ReaderSession.hpp"
#include "reader/SearchController.hpp"
#include "themes/ThemeManager.hpp"
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QListWidget>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QWidget>
#include <memory>
#include <optional>
#include <vector>

namespace openpdf::ui {

class ReaderView : public QWidget {
    Q_OBJECT
public:
    ReaderView(
        std::shared_ptr<application::DocumentService> docService,
        std::shared_ptr<infrastructure::SettingsService> settingsService,
        std::shared_ptr<rendering::RenderCache> renderCache,
        std::shared_ptr<rendering::RenderScheduler> renderScheduler,
        ThemeManager* themeManager,
        QWidget* parent = nullptr);
    ~ReaderView() override;

    void loadSession(const application::OpenedDocumentSession& session);
    void saveCurrentPosition();
    void focusSearch();
    void setLeftPanelVisible(bool visible);
    void setRightPanelVisible(bool visible);
    [[nodiscard]] const std::filesystem::path& filePath() const noexcept { return filePath_; }

signals:
    void homeRequested();
    void fullscreenToggleRequested();

private slots:
    void onAddBookmark();
    void onSearchTriggered();
    void onNextMatch();
    void onPreviousMatch();

private:
    void setupUi();
    void populateOutline();
    void populateBookmarks();
    void populateAttachments();
    void populateInspector();

    void scheduleSave();
    [[nodiscard]] domain::ReadingPosition currentPosition() const;
    void restoreReadingState(const std::optional<domain::ReadingPosition>& position);

    void clearSearchResults();
    void appendSearchResults(const std::vector<domain::SearchResult>& results);
    void showSearchResult(int index);
    void setReadingBackgroundSelection(core::ReadingBackground background);

    std::shared_ptr<application::DocumentService> docService_;
    std::shared_ptr<infrastructure::SettingsService> settingsService_;
    ThemeManager* themeManager_;
    ReaderSession* session_{nullptr};
    SearchController* searchController_{nullptr};

    std::string documentId_;
    std::filesystem::path filePath_;
    std::shared_ptr<engine::IPdfDocument> document_;

    QLabel* titleLabel_{nullptr};
    QWidget* leftPanelContainer_{nullptr};
    QStackedWidget* leftStack_{nullptr};
    QListView* pagesView_{nullptr};
    PageListModel* pageModel_{nullptr};
    QTreeWidget* outlineTree_{nullptr};
    QListWidget* bookmarksList_{nullptr};
    QLineEdit* searchInput_{nullptr};
    QCheckBox* caseSensitiveCheck_{nullptr};
    QCheckBox* wholeWordCheck_{nullptr};
    QListWidget* searchResultsList_{nullptr};
    QLabel* searchSummaryLabel_{nullptr};
    QListWidget* attachmentsList_{nullptr};
    QComboBox* backgroundCombo_{nullptr};
    QComboBox* viewCombo_{nullptr};

    DocumentCanvas* canvas_{nullptr};

    QWidget* rightInspector_{nullptr};
    QLabel* inspectorInfoLabel_{nullptr};

    QSpinBox* pageSpin_{nullptr};
    QLabel* pageTotalLabel_{nullptr};
    QLabel* zoomLabel_{nullptr};
    QLabel* modeLabel_{nullptr};
    QLabel* statusLabel_{nullptr};

    std::vector<domain::SearchResult> searchResults_;
    int currentMatch_{-1};
    bool loadingSession_{false};
};

} // namespace openpdf::ui
