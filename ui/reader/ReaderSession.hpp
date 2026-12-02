#pragma once

#include "openpdf/application/DocumentService.hpp"
#include "openpdf/domain/ReadingPosition.hpp"
#include <QObject>
#include <QString>
#include <memory>
#include <optional>

class QTimer;

namespace openpdf::ui {

/// Owns the reading-state debounce and persistence lifecycle.
///
/// Scroll events update an in-memory pending position and restart a single
/// timer; SQLite is written only after the user pauses, or when the tab is
/// closed. This keeps high-frequency scrolling off the database path.
class ReaderSession : public QObject {
    Q_OBJECT
public:
    explicit ReaderSession(
        std::shared_ptr<application::DocumentService> documentService,
        QObject* parent = nullptr);
    ~ReaderSession() override;

    void begin(const std::string& documentId);
    void end();

    void schedule(const domain::ReadingPosition& position);
    void saveNow(const domain::ReadingPosition& position);
    void flush();

    void setDebounceInterval(int milliseconds);
    [[nodiscard]] int debounceInterval() const noexcept;

signals:
    void saveFailed(const QString& message);

private:
    void commit();

    std::shared_ptr<application::DocumentService> documentService_;
    QTimer* timer_{nullptr};
    std::optional<domain::ReadingPosition> pending_;
    std::string documentId_;
};

} // namespace openpdf::ui
