#pragma once

#include "openpdf/application/DocumentService.hpp"
#include "openpdf/infrastructure/SettingsService.hpp"
#include "openpdf/platform/FileSystemWatcher.hpp"
#include "openpdf/platform/PlatformServices.hpp"
#include "openpdf/workspace/LibraryService.hpp"
#include "themes/ThemeManager.hpp"
#include <QFutureWatcher>
#include <QStringList>
#include <QWidget>
#include <atomic>
#include <memory>

class QComboBox;
class QLabel;
class QListView;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QTimer;
class QToolButton;

namespace openpdf::ui {

class LibraryModel;
class LibraryGridDelegate;
class LibraryListDelegate;
class DropOverlay;

class HomeScreen : public QWidget {
    Q_OBJECT
public:
    enum class State {
        Empty,
        Scanning,
        Library
    };

    HomeScreen(
        std::shared_ptr<application::DocumentService> docService,
        std::shared_ptr<workspace::LibraryService> libraryService,
        std::shared_ptr<infrastructure::SettingsService> settingsService,
        ThemeManager* themeManager,
        platform::PlatformServices platform = {},
        QWidget* parent = nullptr);
    ~HomeScreen() override;

    void refresh();

    /// Handles dropped paths (PDF files and folders). Also used by the main
    /// window when a drop lands outside the library viewport.
    void handleDroppedPaths(const QStringList& paths);

    [[nodiscard]] State currentState() const noexcept { return state_; }

    void showAddFolderDialog();
    void rescanAll();
    void requestImport();

signals:
    void openFileRequested(const QString& filePath);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private slots:
    void onImportClicked();
    void onAddFolderClicked();
    void onRescanClicked();
    void onScanProgress(int discoveredCount, const QString& currentPath);
    void onScanFinished();
    void onSortChanged(int index);
    void onSortDirectionClicked();
    void onViewModeChanged();
    void onWatchedPathsChanged(const QStringList& paths);
    void onWatchOverflow(const QString& reason);

private:
    void setupUi();
    void setupEmptyPage();
    void setupScanningPage();
    void setupLibraryPage();
    void applyThemedIcons();
    void updateState();
    void reloadLibrary();
    void startScan(const std::vector<std::string>& folders);
    void cancelScan();
    void syncWatcher();
    void scheduleReconcileScan();
    void rebuildFolderMenu();
    void showContextMenu(const QPoint& viewportPos);
    void openRow(int row);
    void showInfoForRow(int row);
    void togglePinForRow(int row);
    void removeFromLibraryForRow(int row);
    void deleteForRow(int row);
    void importPaths(const QStringList& paths, bool openFirst);
    void addFolderFromDialog();
    void removeFolder(const QString& folder);
    void updateContinueButton();

    [[nodiscard]] int selectedRow() const;
    [[nodiscard]] std::vector<std::string> registeredFolders() const;

    std::shared_ptr<application::DocumentService> docService_;
    std::shared_ptr<workspace::LibraryService> libraryService_;
    std::shared_ptr<infrastructure::SettingsService> settingsService_;
    ThemeManager* themeManager_;
    platform::PlatformServices platform_;

    std::unique_ptr<platform::FileSystemWatcher> watcher_;
    QTimer* watcherDebounce_{nullptr};

    QStackedWidget* stateStack_{nullptr};
    QWidget* emptyPage_{nullptr};
    QWidget* scanningPage_{nullptr};
    QWidget* libraryPage_{nullptr};

    QLabel* emptyTitleLabel_{nullptr};
    QLabel* emptyDescriptionLabel_{nullptr};
    QPushButton* emptySelectFolderButton_{nullptr};
    QPushButton* emptyImportButton_{nullptr};

    QLabel* scanLabel_{nullptr};
    QLabel* scanCountLabel_{nullptr};
    QProgressBar* scanProgress_{nullptr};
    QPushButton* scanCancelButton_{nullptr};

    QLabel* engineStatusLabel_{nullptr};
    QLabel* libraryCountLabel_{nullptr};
    QPushButton* continueButton_{nullptr};
    QComboBox* sortCombo_{nullptr};
    QToolButton* sortDirectionButton_{nullptr};
    QToolButton* gridViewButton_{nullptr};
    QToolButton* listViewButton_{nullptr};
    QToolButton* foldersButton_{nullptr};
    QToolButton* rescanButton_{nullptr};
    QToolButton* importButton_{nullptr};
    QToolButton* addFolderButton_{nullptr};

    QListView* view_{nullptr};
    LibraryModel* model_{nullptr};
    LibraryGridDelegate* gridDelegate_{nullptr};
    LibraryListDelegate* listDelegate_{nullptr};

    DropOverlay* dropOverlay_{nullptr};
    QFutureWatcher<workspace::ScanResult>* scanWatcher_{nullptr};
    std::shared_ptr<std::atomic_bool> scanCancel_;
    bool scanning_{false};
    bool pendingRescan_{false};
    bool firstScan_{false};
    QString scanRoot_;
    State state_{State::Empty};
    QString continueFilePath_;
};

} // namespace openpdf::ui
