#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace openpdf::infrastructure {

SqliteWorkspaceRepository::SqliteWorkspaceRepository(const std::filesystem::path& dbPath)
    : dbPath_(dbPath)
    , connectionName_(QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString()) {}

SqliteWorkspaceRepository::~SqliteWorkspaceRepository() {
    const QString conn = QString::fromStdString(connectionName_);
    if (QSqlDatabase::contains(conn)) {
        {
            QSqlDatabase db = QSqlDatabase::database(conn, false);
            if (db.isOpen()) {
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(conn);
    }
}

core::VoidResult SqliteWorkspaceRepository::initialize() {
    QFileInfo info(QString::fromStdString(dbPath_.string()));
    QDir().mkpath(info.absolutePath());

    const QString conn = QString::fromStdString(connectionName_);
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", conn);
    db.setDatabaseName(info.absoluteFilePath());
    if (!db.open()) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::DatabaseError,
            db.lastError().text().toStdString(),
            dbPath_.string()));
    }

    QSqlQuery q(db);
    const char* stmts[] = {
        R"(CREATE TABLE IF NOT EXISTS library_entries (
            document_id TEXT PRIMARY KEY,
            file_path TEXT NOT NULL,
            file_name TEXT NOT NULL,
            title TEXT NOT NULL DEFAULT '',
            file_size_bytes INTEGER NOT NULL DEFAULT 0,
            page_count INTEGER NOT NULL DEFAULT 0,
            is_pinned INTEGER NOT NULL DEFAULT 0,
            is_available INTEGER NOT NULL DEFAULT 1,
            last_opened_ms INTEGER NOT NULL DEFAULT 0,
            added_at_ms INTEGER NOT NULL DEFAULT 0
        ))",
        R"(CREATE TABLE IF NOT EXISTS reading_positions (
            document_id TEXT PRIMARY KEY,
            page_index INTEGER NOT NULL DEFAULT 0,
            scroll_offset_y REAL NOT NULL DEFAULT 0.0,
            zoom_factor REAL NOT NULL DEFAULT 1.0,
            zoom_mode INTEGER NOT NULL DEFAULT 1,
            view_mode INTEGER NOT NULL DEFAULT 0,
            rotation INTEGER NOT NULL DEFAULT 0,
            updated_at_ms INTEGER NOT NULL DEFAULT 0
        ))",
        R"(CREATE TABLE IF NOT EXISTS bookmarks (
            id TEXT PRIMARY KEY,
            document_id TEXT NOT NULL,
            page_index INTEGER NOT NULL,
            title TEXT NOT NULL,
            created_at_ms INTEGER NOT NULL DEFAULT 0
        ))"
    };

    for (const char* sql : stmts) {
        if (!q.exec(QString::fromUtf8(sql))) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::DatabaseError,
                q.lastError().text().toStdString()));
        }
    }
    return {};
}

core::VoidResult SqliteWorkspaceRepository::upsertLibraryEntry(const domain::LibraryEntry& e) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare(R"(
        INSERT INTO library_entries
            (document_id, file_path, file_name, title, file_size_bytes, page_count, is_pinned, is_available, last_opened_ms, added_at_ms)
        VALUES
            (:id, :path, :name, :title, :size, :pages, :pinned, :avail, :last, :added)
        ON CONFLICT(document_id) DO UPDATE SET
            file_path = excluded.file_path,
            file_name = excluded.file_name,
            title = CASE WHEN excluded.title != '' THEN excluded.title ELSE library_entries.title END,
            file_size_bytes = excluded.file_size_bytes,
            page_count = CASE WHEN excluded.page_count > 0 THEN excluded.page_count ELSE library_entries.page_count END,
            is_available = excluded.is_available,
            last_opened_ms = MAX(library_entries.last_opened_ms, excluded.last_opened_ms)
    )");
    q.bindValue(":id", QString::fromStdString(e.documentId));
    q.bindValue(":path", QString::fromStdString(e.filePath));
    q.bindValue(":name", QString::fromStdString(e.fileName));
    q.bindValue(":title", QString::fromStdString(e.title));
    q.bindValue(":size", static_cast<qint64>(e.fileSizeBytes));
    q.bindValue(":pages", e.pageCount);
    q.bindValue(":pinned", e.isPinned ? 1 : 0);
    q.bindValue(":avail", e.isAvailable ? 1 : 0);
    q.bindValue(":last", static_cast<qint64>(e.lastOpenedEpochMs));
    q.bindValue(":added", static_cast<qint64>(e.addedAtEpochMs));

    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

static domain::LibraryEntry readLibraryRow(const QSqlQuery& q) {
    domain::LibraryEntry e;
    e.documentId = q.value(0).toString().toStdString();
    e.filePath = q.value(1).toString().toStdString();
    e.fileName = q.value(2).toString().toStdString();
    e.title = q.value(3).toString().toStdString();
    e.fileSizeBytes = static_cast<uint64_t>(q.value(4).toLongLong());
    e.pageCount = q.value(5).toInt();
    e.isPinned = q.value(6).toInt() != 0;
    e.isAvailable = q.value(7).toInt() != 0;
    e.lastOpenedEpochMs = q.value(8).toLongLong();
    e.addedAtEpochMs = q.value(9).toLongLong();
    return e;
}

core::Result<std::vector<domain::LibraryEntry>> SqliteWorkspaceRepository::allLibraryEntries() const {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    if (!q.exec("SELECT document_id, file_path, file_name, title, file_size_bytes, page_count, is_pinned, is_available, last_opened_ms, added_at_ms FROM library_entries ORDER BY added_at_ms DESC")) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    std::vector<domain::LibraryEntry> out;
    while (q.next()) {
        out.push_back(readLibraryRow(q));
    }
    return out;
}

core::Result<std::vector<domain::LibraryEntry>> SqliteWorkspaceRepository::recentDocuments(int limit) const {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("SELECT document_id, file_path, file_name, title, file_size_bytes, page_count, is_pinned, is_available, last_opened_ms, added_at_ms FROM library_entries WHERE last_opened_ms > 0 ORDER BY last_opened_ms DESC LIMIT :lim");
    q.bindValue(":lim", limit);
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    std::vector<domain::LibraryEntry> out;
    while (q.next()) {
        out.push_back(readLibraryRow(q));
    }
    return out;
}

core::Result<std::vector<domain::LibraryEntry>> SqliteWorkspaceRepository::pinnedDocuments() const {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    if (!q.exec("SELECT document_id, file_path, file_name, title, file_size_bytes, page_count, is_pinned, is_available, last_opened_ms, added_at_ms FROM library_entries WHERE is_pinned = 1 ORDER BY last_opened_ms DESC")) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    std::vector<domain::LibraryEntry> out;
    while (q.next()) {
        out.push_back(readLibraryRow(q));
    }
    return out;
}

core::VoidResult SqliteWorkspaceRepository::setPinned(const std::string& documentId, bool pinned) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("UPDATE library_entries SET is_pinned = :p WHERE document_id = :id");
    q.bindValue(":p", pinned ? 1 : 0);
    q.bindValue(":id", QString::fromStdString(documentId));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::VoidResult SqliteWorkspaceRepository::setAvailability(const std::string& documentId, bool available) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("UPDATE library_entries SET is_available = :a WHERE document_id = :id");
    q.bindValue(":a", available ? 1 : 0);
    q.bindValue(":id", QString::fromStdString(documentId));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::VoidResult SqliteWorkspaceRepository::removeLibraryEntry(const std::string& documentId) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("DELETE FROM library_entries WHERE document_id = :id");
    q.bindValue(":id", QString::fromStdString(documentId));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::VoidResult SqliteWorkspaceRepository::saveReadingPosition(const domain::ReadingPosition& pos) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare(R"(
        INSERT INTO reading_positions
            (document_id, page_index, scroll_offset_y, zoom_factor, zoom_mode, view_mode, rotation, updated_at_ms)
        VALUES
            (:id, :page, :scroll, :zoom, :zmode, :vmode, :rot, :upd)
        ON CONFLICT(document_id) DO UPDATE SET
            page_index = excluded.page_index,
            scroll_offset_y = excluded.scroll_offset_y,
            zoom_factor = excluded.zoom_factor,
            zoom_mode = excluded.zoom_mode,
            view_mode = excluded.view_mode,
            rotation = excluded.rotation,
            updated_at_ms = excluded.updated_at_ms
    )");
    q.bindValue(":id", QString::fromStdString(pos.documentId));
    q.bindValue(":page", pos.pageIndex);
    q.bindValue(":scroll", pos.scrollOffsetY);
    q.bindValue(":zoom", pos.zoomFactor);
    q.bindValue(":zmode", static_cast<int>(pos.zoomMode));
    q.bindValue(":vmode", static_cast<int>(pos.viewMode));
    q.bindValue(":rot", static_cast<int>(pos.rotation));
    q.bindValue(":upd", static_cast<qint64>(pos.updatedAtEpochMs));

    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::Result<std::optional<domain::ReadingPosition>> SqliteWorkspaceRepository::loadReadingPosition(const std::string& documentId) const {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("SELECT document_id, page_index, scroll_offset_y, zoom_factor, zoom_mode, view_mode, rotation, updated_at_ms FROM reading_positions WHERE document_id = :id");
    q.bindValue(":id", QString::fromStdString(documentId));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    if (!q.next()) {
        return std::optional<domain::ReadingPosition>{std::nullopt};
    }
    domain::ReadingPosition pos;
    pos.documentId = q.value(0).toString().toStdString();
    pos.pageIndex = q.value(1).toInt();
    pos.scrollOffsetY = q.value(2).toDouble();
    pos.zoomFactor = q.value(3).toDouble();
    pos.zoomMode = static_cast<core::ZoomMode>(q.value(4).toInt());
    pos.viewMode = static_cast<core::ViewMode>(q.value(5).toInt());
    pos.rotation = static_cast<core::Rotation>(q.value(6).toInt());
    pos.updatedAtEpochMs = q.value(7).toLongLong();
    return std::optional<domain::ReadingPosition>{pos};
}

core::VoidResult SqliteWorkspaceRepository::addBookmark(const domain::Bookmark& b) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("INSERT OR REPLACE INTO bookmarks (id, document_id, page_index, title, created_at_ms) VALUES (:id, :doc, :page, :title, :created)");
    q.bindValue(":id", QString::fromStdString(b.id));
    q.bindValue(":doc", QString::fromStdString(b.documentId));
    q.bindValue(":page", b.pageIndex);
    q.bindValue(":title", QString::fromStdString(b.title));
    q.bindValue(":created", static_cast<qint64>(b.createdAtEpochMs));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::VoidResult SqliteWorkspaceRepository::removeBookmark(const std::string& bookmarkId) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("DELETE FROM bookmarks WHERE id = :id");
    q.bindValue(":id", QString::fromStdString(bookmarkId));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::Result<std::vector<domain::Bookmark>> SqliteWorkspaceRepository::bookmarksForDocument(const std::string& documentId) const {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("SELECT id, document_id, page_index, title, created_at_ms FROM bookmarks WHERE document_id = :doc ORDER BY page_index ASC");
    q.bindValue(":doc", QString::fromStdString(documentId));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    std::vector<domain::Bookmark> out;
    while (q.next()) {
        domain::Bookmark b;
        b.id = q.value(0).toString().toStdString();
        b.documentId = q.value(1).toString().toStdString();
        b.pageIndex = q.value(2).toInt();
        b.title = q.value(3).toString().toStdString();
        b.createdAtEpochMs = q.value(4).toLongLong();
        out.push_back(std::move(b));
    }
    return out;
}

} // namespace openpdf::infrastructure
