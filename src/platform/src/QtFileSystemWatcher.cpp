#include "openpdf/platform/FileSystemWatcher.hpp"
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QSet>
#include <QTimer>

namespace openpdf::platform {

namespace {
constexpr int kMaxWatchedDirectories = 4000;

QString toQStringPath(const std::filesystem::path& path) {
#ifdef Q_OS_WIN
    return QString::fromStdWString(path.native());
#else
    const auto value = path.u8string();
    return QString::fromUtf8(reinterpret_cast<const char*>(value.data()),
                             static_cast<qsizetype>(value.size()));
#endif
}
}

class QtFileSystemWatcher final : public FileSystemWatcher {
public:
    explicit QtFileSystemWatcher(QObject* parent) : FileSystemWatcher(parent) {
        watcher_ = new QFileSystemWatcher(this);
        debounce_.setSingleShot(true);
        debounce_.setInterval(700);
        connect(&debounce_, &QTimer::timeout, this, &QtFileSystemWatcher::flush);
        connect(watcher_, &QFileSystemWatcher::directoryChanged, this, &QtFileSystemWatcher::onDirectoryChanged);
        connect(watcher_, &QFileSystemWatcher::fileChanged, this, &QtFileSystemWatcher::onFileChanged);
    }

    void setRoots(const std::vector<std::filesystem::path>& roots) override {
        const bool restart = running_;
        stop();
        roots_.clear();
        for (const auto& root : roots) roots_.append(toQStringPath(root));
        if (restart) start();
    }

    void start() override {
        running_ = true;
        watchedDirectories_.clear();
        for (const QString& root : roots_) {
            const QFileInfo info(root);
            if (!info.exists() || !info.isDir()) {
                emit rootUnavailable(root);
                continue;
            }
            watchTree(info.absoluteFilePath());
        }
    }

    void stop() override {
        running_ = false;
        debounce_.stop();
        pending_.clear();
        const QStringList watched = watcher_->directories();
        if (!watched.isEmpty()) watcher_->removePaths(watched);
        watchedDirectories_.clear();
    }

private:
    void watchTree(const QString& root) {
        addDirectory(root);
        QDirIterator it(root, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            if (watchedDirectories_.size() >= kMaxWatchedDirectories) {
                emit watchOverflow(QStringLiteral("Directory watch limit reached in %1; reconciliation is required.").arg(root));
                break;
            }
            addDirectory(it.next());
        }
    }

    void addDirectory(const QString& path) {
        const QString clean = QDir::cleanPath(path);
        if (watchedDirectories_.contains(clean)) return;
        if (watcher_->addPath(clean)) watchedDirectories_.insert(clean);
        else emit watchOverflow(QStringLiteral("Unable to watch directory: %1").arg(clean));
    }

    void onDirectoryChanged(const QString& path) {
        pending_.insert(path);
        QDir dir(path);
        const auto entries = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo& entry : entries) {
            if (entry.isSymLink()) continue;
            const QString child = QDir::cleanPath(entry.absoluteFilePath());
            if (!watchedDirectories_.contains(child)) {
                if (watchedDirectories_.size() >= kMaxWatchedDirectories) {
                    emit watchOverflow(QStringLiteral("Directory watch limit reached."));
                    break;
                }
                addDirectory(child);
            }
        }
        schedule();
    }

    void onFileChanged(const QString& path) {
        pending_.insert(path);
        schedule();
    }

    void schedule() {
        if (!debounce_.isActive()) debounce_.start();
    }

    void flush() {
        if (pending_.isEmpty()) return;
        QStringList paths(pending_.begin(), pending_.end());
        paths.sort();
        pending_.clear();
        emit pathsChanged(paths);
    }

    QFileSystemWatcher* watcher_{nullptr};
    QTimer debounce_;
    QStringList roots_;
    QSet<QString> watchedDirectories_;
    QSet<QString> pending_;
    bool running_{false};
};

std::unique_ptr<FileSystemWatcher> createFileSystemWatcher(QObject* parent) {
    return std::make_unique<QtFileSystemWatcher>(parent);
}

} // namespace openpdf::platform
