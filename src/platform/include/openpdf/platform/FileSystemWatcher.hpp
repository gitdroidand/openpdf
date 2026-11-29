#pragma once

#include <QObject>
#include <QStringList>
#include <filesystem>
#include <memory>
#include <vector>

namespace openpdf::platform {

/// Platform-neutral filesystem monitoring contract. Implementations may use
/// native APIs or Qt, but consumers only depend on this interface.
class FileSystemWatcher : public QObject {
    Q_OBJECT
public:
    explicit FileSystemWatcher(QObject* parent = nullptr)
        : QObject(parent) {}
    ~FileSystemWatcher() override = default;

    virtual void setRoots(const std::vector<std::filesystem::path>& roots) = 0;
    virtual void start() = 0;
    virtual void stop() = 0;

signals:
    /// Debounced notification that paths under a watched root changed.
    void pathsChanged(const QStringList& paths);

    /// The underlying OS watcher could not cover every directory (limits,
    /// overflow). Consumers should perform a full reconciliation scan.
    void watchOverflow(const QString& reason);

    /// A root could not be watched at all (for example, it was removed).
    void rootUnavailable(const QString& root);
};

/// Creates the default platform watcher implementation.
[[nodiscard]] std::unique_ptr<FileSystemWatcher> createFileSystemWatcher(QObject* parent = nullptr);

} // namespace openpdf::platform
