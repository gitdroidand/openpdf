#pragma once

#include "home/HomeScreen.hpp"
#include "openpdf/application/DocumentService.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/platform/PlatformServices.hpp"
#include "openpdf/rendering/RenderCache.hpp"
#include "openpdf/rendering/RenderScheduler.hpp"
#include "openpdf/workspace/LibraryService.hpp"
#include "themes/ThemeManager.hpp"
#include <QMainWindow>
#include <QTabWidget>
#include <memory>

namespace openpdf::ui {

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(
        std::shared_ptr<application::DocumentService> docService,
        std::shared_ptr<workspace::LibraryService> libraryService,
        std::shared_ptr<infrastructure::SettingsService> settingsService,
        std::shared_ptr<rendering::RenderCache> renderCache,
        std::shared_ptr<rendering::RenderScheduler> renderScheduler,
        ThemeManager* themeManager,
        platform::PlatformServices platform = {},
        QWidget* parent = nullptr);

public slots:
    void openFile(const QString& filePath);
    void openFiles(const QStringList& filePaths);
    void registerPdfHandler();

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onTabCloseRequested(int index);
    void onThemeChanged(core::ThemeMode mode);

private:
    void setupUi();
    void setupShortcuts();
    void setupMenus();

    std::shared_ptr<application::DocumentService> docService_;
    std::shared_ptr<workspace::LibraryService> libraryService_;
    std::shared_ptr<infrastructure::SettingsService> settingsService_;
    std::shared_ptr<rendering::RenderCache> renderCache_;
    std::shared_ptr<rendering::RenderScheduler> renderScheduler_;
    ThemeManager* themeManager_;
    platform::PlatformServices platform_;

    QTabWidget* tabs_{nullptr};
    HomeScreen* homeScreen_{nullptr};
};

} // namespace openpdf::ui
