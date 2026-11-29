#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QLocalServer;

namespace openpdf::platform {

/// Reliable single-instance coordinator and document-open request router.
///
/// The first instance starts a local server. Later instances forward their
/// requested file paths and exit. Paths are transported as UTF-16 QString
/// values, so Unicode and spaces are preserved exactly.
class SingleInstance : public QObject {
    Q_OBJECT
public:
    explicit SingleInstance(QString key, QObject* parent = nullptr);
    ~SingleInstance() override;

    /// Returns true when this process became the primary instance. Returns
    /// false when another live instance owns the key (nothing else is done).
    [[nodiscard]] bool tryBecomePrimary();

    /// Forwards open requests to the primary instance. Returns false when no
    /// live primary instance could be reached.
    [[nodiscard]] bool sendOpenRequest(const QStringList& filePaths);

    [[nodiscard]] bool isPrimary() const noexcept { return primary_; }

signals:
    void openRequested(const QStringList& filePaths);

private:
    void onNewConnection();

    QString key_;
    QString serverName_;
    bool primary_{false};
    QLocalServer* server_{nullptr};
};

} // namespace openpdf::platform
