#pragma once

#include "openpdf/application/DocumentService.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/workspace/LibraryService.hpp"
#include "themes/ThemeManager.hpp"
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QWidget>
#include <memory>

namespace openpdf::ui {

class HomeScreen : public QWidget {
    Q_OBJECT
public:
    HomeScreen(
        std::shared_ptr<application::DocumentService> docService,
        std::shared_ptr<workspace::LibraryService> libraryService,
        std::shared_ptr<infrastructure::SettingsService> settingsService,
        ThemeManager* themeManager,
        QWidget* parent = nullptr);

    void refresh();

signals:
    void openFileRequested(const QString& filePath);

private slots:
    void onImportClicked();
    void onAddFolderClicked();
    void onRescanClicked();
    void onItemActivated(QListWidgetItem* item);

private:
    void setupUi();
    void populateList(QListWidget* list, const std::vector<domain::LibraryEntry>& entries);

    std::shared_ptr<application::DocumentService> docService_;
    std::shared_ptr<workspace::LibraryService> libraryService_;
    std::shared_ptr<infrastructure::SettingsService> settingsService_;
    ThemeManager* themeManager_;

    QLabel* engineStatusLabel_{nullptr};
    QPushButton* continueBtn_{nullptr};
    QString continueFilePath_;
    QListWidget* pinnedList_{nullptr};
    QListWidget* recentList_{nullptr};
    QListWidget* libraryList_{nullptr};
    QLabel* emptyStateLabel_{nullptr};
};

} // namespace openpdf::ui
