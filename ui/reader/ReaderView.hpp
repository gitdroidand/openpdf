#pragma once

#include "openpdf/application/DocumentService.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "reader/DocumentCanvas.hpp"
#include "themes/ThemeManager.hpp"
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QWidget>
#include <memory>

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

private:
    void setupUi();
    void populateOutline();
    void populateBookmarks();
    void populateAttachments();
    void populateInspector();

    std::shared_ptr<application::DocumentService> docService_;
    std::shared_ptr<infrastructure::SettingsService> settingsService_;
    ThemeManager* themeManager_;

    std::string documentId_;
    std::filesystem::path filePath_;
    std::shared_ptr<engine::IPdfDocument> document_;

    QLabel* titleLabel_{nullptr};
    QWidget* leftPanelContainer_{nullptr};
    QStackedWidget* leftStack_{nullptr};
    QListWidget* pagesList_{nullptr};
    QTreeWidget* outlineTree_{nullptr};
    QListWidget* bookmarksList_{nullptr};
    QLineEdit* searchInput_{nullptr};
    QListWidget* searchResultsList_{nullptr};
    QListWidget* attachmentsList_{nullptr};

    DocumentCanvas* canvas_{nullptr};

    QWidget* rightInspector_{nullptr};
    QLabel* inspectorInfoLabel_{nullptr};

    QSpinBox* pageSpin_{nullptr};
    QLabel* pageTotalLabel_{nullptr};
    QLabel* zoomLabel_{nullptr};
    QLabel* modeLabel_{nullptr};
    QLabel* statusLabel_{nullptr};
};

} // namespace openpdf::ui
