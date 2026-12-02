#include "openpdf/infrastructure/SqliteWorkspaceRepository.hpp"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QUuid>
#include <QVariant>

namespace openpdf::infrastructure {

namespace {

constexpr int kSchemaVersion = 7;

const char* kLibrarySelect =
    "SELECT document_id, file_path, file_name, title, file_size_bytes, page_count, "
    "is_pinned, is_available, last_opened_ms, added_at_ms, author, subject, creator, "
    "producer, creation_date, modification_date, folder_root, last_modified_ms, "
    "last_indexed_ms, thumbnail_ref, last_read_page FROM library_entries";

domain::LibraryEntry readLibraryRow(const QSqlQuery& q) {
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
    e.author = q.value(10).toString().toStdString();
    e.subject = q.value(11).toString().toStdString();
    e.creator = q.value(12).toString().toStdString();
    e.producer = q.value(13).toString().toStdString();
    e.creationDate = q.value(14).toString().toStdString();
    e.modificationDate = q.value(15).toString().toStdString();
    e.folderRoot = q.value(16).toString().toStdString();
    e.lastModifiedEpochMs = q.value(17).toLongLong();
    e.lastIndexedEpochMs = q.value(18).toLongLong();
    e.thumbnailRef = q.value(19).toString().toStdString();
    e.lastReadPage = q.value(20).toInt();
    return e;
}

} // namespace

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

core::VoidResult SqliteWorkspaceRepository::ensureColumn(
    const char* table,
    const char* column,
    const char* definition) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery info(db);
    if (!info.exec(QStringLiteral("PRAGMA table_info(%1)").arg(QString::fromUtf8(table)))) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::DatabaseError,
            info.lastError().text().toStdString()));
    }
    while (info.next()) {
        if (info.value(1).toString() == QString::fromUtf8(column)) {
            return {};
        }
    }

    QSqlQuery alter(db);
    const QString sql = QStringLiteral("ALTER TABLE %1 ADD COLUMN %2 %3")
                            .arg(QString::fromUtf8(table),
                                 QString::fromUtf8(column),
                                 QString::fromUtf8(definition));
    if (!alter.exec(sql)) {
        return std::unexpected(core::Error::make(
            core::ErrorCode::DatabaseError,
            alter.lastError().text().toStdString(),
            sql.toStdString()));
    }
    return {};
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
            added_at_ms INTEGER NOT NULL DEFAULT 0,
            author TEXT NOT NULL DEFAULT '',
            subject TEXT NOT NULL DEFAULT '',
            creator TEXT NOT NULL DEFAULT '',
            producer TEXT NOT NULL DEFAULT '',
            creation_date TEXT NOT NULL DEFAULT '',
            modification_date TEXT NOT NULL DEFAULT '',
            folder_root TEXT NOT NULL DEFAULT '',
            last_modified_ms INTEGER NOT NULL DEFAULT 0,
            last_indexed_ms INTEGER NOT NULL DEFAULT 0,
            thumbnail_ref TEXT NOT NULL DEFAULT '',
            last_read_page INTEGER NOT NULL DEFAULT 0
        ))",
        R"(CREATE TABLE IF NOT EXISTS reading_positions (
            document_id TEXT PRIMARY KEY,
            page_index INTEGER NOT NULL DEFAULT 0,
            scroll_offset_y REAL NOT NULL DEFAULT 0.0,
            zoom_factor REAL NOT NULL DEFAULT 1.0,
            zoom_mode INTEGER NOT NULL DEFAULT 1,
            view_mode INTEGER NOT NULL DEFAULT 0,
            rotation INTEGER NOT NULL DEFAULT 0,
            background INTEGER NOT NULL DEFAULT 0,
            updated_at_ms INTEGER NOT NULL DEFAULT 0
        ))",
        R"(CREATE TABLE IF NOT EXISTS bookmarks (
            id TEXT PRIMARY KEY,
            document_id TEXT NOT NULL,
            page_index INTEGER NOT NULL,
            title TEXT NOT NULL,
            created_at_ms INTEGER NOT NULL DEFAULT 0
        ))",
        R"(CREATE TABLE IF NOT EXISTS indexed_folders (
            path TEXT PRIMARY KEY,
            added_at_ms INTEGER NOT NULL DEFAULT 0
        ))"
    };

    for (const char* sql : stmts) {
        if (!q.exec(QString::fromUtf8(sql))) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::DatabaseError,
                q.lastError().text().toStdString()));
        }
    }

    // Safe additive migrations for databases created by earlier milestones.
    struct ColumnMigration {
        const char* name;
        const char* definition;
    };
    const ColumnMigration migrations[] = {
        {"author", "TEXT NOT NULL DEFAULT ''"},
        {"subject", "TEXT NOT NULL DEFAULT ''"},
        {"creator", "TEXT NOT NULL DEFAULT ''"},
        {"producer", "TEXT NOT NULL DEFAULT ''"},
        {"creation_date", "TEXT NOT NULL DEFAULT ''"},
        {"modification_date", "TEXT NOT NULL DEFAULT ''"},
        {"folder_root", "TEXT NOT NULL DEFAULT ''"},
        {"last_modified_ms", "INTEGER NOT NULL DEFAULT 0"},
        {"last_indexed_ms", "INTEGER NOT NULL DEFAULT 0"},
        {"thumbnail_ref", "TEXT NOT NULL DEFAULT ''"},
        {"last_read_page", "INTEGER NOT NULL DEFAULT 0"}
    };
    for (const auto& migration : migrations) {
        auto res = ensureColumn("library_entries", migration.name, migration.definition);
        if (!res.has_value()) {
            return res;
        }
    }

    // Reading-position migrations keep older databases readable. SQLite's
    // ALTER TABLE ADD COLUMN preserves all existing rows and defaults.
    const struct {
        const char* name;
        const char* definition;
    } positionMigrations[] = {
        {"background", "INTEGER NOT NULL DEFAULT 0"}
    };
    for (const auto& migration : positionMigrations) {
        auto res = ensureColumn("reading_positions", migration.name, migration.definition);
        if (!res.has_value()) {
            return res;
        }
    }

    // Indexes reference columns added by the migrations above, so they must be
    // created only after every legacy database has been brought up to date.
    const char* indexes[] = {
        "CREATE INDEX IF NOT EXISTS idx_library_folder_root ON library_entries(folder_root)",
        "CREATE INDEX IF NOT EXISTS idx_library_pinned ON library_entries(is_pinned)"};
    for (const char* sql : indexes) {
        if (!q.exec(QString::fromUtf8(sql))) {
            return std::unexpected(core::Error::make(
                core::ErrorCode::DatabaseError,
                q.lastError().text().toStdString()));
        }
    }

    QSqlQuery versionQuery(db);
    if (versionQuery.exec(QStringLiteral("PRAGMA user_version = %1").arg(kSchemaVersion))) {
        // Version marker is best effort; the additive migrations above are authoritative.
    }

    return {};
}

core::VoidResult SqliteWorkspaceRepository::upsertLibraryEntry(const domain::LibraryEntry& e) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare(R"(
        INSERT INTO library_entries
            (document_id, file_path, file_name, title, file_size_bytes, page_count,
             is_pinned, is_available, last_opened_ms, added_at_ms, author, subject,
             creator, producer, creation_date, modification_date, folder_root,
             last_modified_ms, last_indexed_ms, thumbnail_ref, last_read_page)
        VALUES
            (:id, :path, :name, :title, :size, :pages,
             :pinned, :avail, :last, :added, :author, :subject,
             :creator, :producer, :created, :modified, :folder,
             :mtime, :indexed, :thumb, :readpage)
        ON CONFLICT(document_id) DO UPDATE SET
            file_path = excluded.file_path,
            file_name = excluded.file_name,
            title = CASE WHEN excluded.title != '' THEN excluded.title ELSE library_entries.title END,
            file_size_bytes = excluded.file_size_bytes,
            page_count = CASE WHEN excluded.page_count > 0 THEN excluded.page_count ELSE library_entries.page_count END,
            is_available = excluded.is_available,
            added_at_ms = CASE WHEN library_entries.added_at_ms > 0 THEN library_entries.added_at_ms ELSE excluded.added_at_ms END,
            last_opened_ms = MAX(library_entries.last_opened_ms, excluded.last_opened_ms),
            author = CASE WHEN excluded.author != '' THEN excluded.author ELSE library_entries.author END,
            subject = CASE WHEN excluded.subject != '' THEN excluded.subject ELSE library_entries.subject END,
            creator = CASE WHEN excluded.creator != '' THEN excluded.creator ELSE library_entries.creator END,
            producer = CASE WHEN excluded.producer != '' THEN excluded.producer ELSE library_entries.producer END,
            creation_date = CASE WHEN excluded.creation_date != '' THEN excluded.creation_date ELSE library_entries.creation_date END,
            modification_date = CASE WHEN excluded.modification_date != '' THEN excluded.modification_date ELSE library_entries.modification_date END,
            folder_root = CASE WHEN excluded.folder_root != '' THEN excluded.folder_root ELSE library_entries.folder_root END,
            last_modified_ms = CASE WHEN excluded.last_modified_ms > 0 THEN excluded.last_modified_ms ELSE library_entries.last_modified_ms END,
            last_indexed_ms = CASE WHEN excluded.last_indexed_ms > 0 THEN excluded.last_indexed_ms ELSE library_entries.last_indexed_ms END,
            thumbnail_ref = CASE WHEN excluded.thumbnail_ref != '' THEN excluded.thumbnail_ref ELSE library_entries.thumbnail_ref END,
            last_read_page = CASE WHEN excluded.last_read_page > 0 THEN excluded.last_read_page ELSE library_entries.last_read_page END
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
    q.bindValue(":author", QString::fromStdString(e.author));
    q.bindValue(":subject", QString::fromStdString(e.subject));
    q.bindValue(":creator", QString::fromStdString(e.creator));
    q.bindValue(":producer", QString::fromStdString(e.producer));
    q.bindValue(":created", QString::fromStdString(e.creationDate));
    q.bindValue(":modified", QString::fromStdString(e.modificationDate));
    q.bindValue(":folder", QString::fromStdString(e.folderRoot));
    q.bindValue(":mtime", static_cast<qint64>(e.lastModifiedEpochMs));
    q.bindValue(":indexed", static_cast<qint64>(e.lastIndexedEpochMs));
    q.bindValue(":thumb", QString::fromStdString(e.thumbnailRef));
    q.bindValue(":readpage", e.lastReadPage);

    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::Result<std::vector<domain::LibraryEntry>> SqliteWorkspaceRepository::allLibraryEntries() const {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    if (!q.exec(QString::fromUtf8(kLibrarySelect) + " ORDER BY is_pinned DESC, added_at_ms DESC")) {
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
    q.prepare(QString::fromUtf8(kLibrarySelect) +
              " WHERE last_opened_ms > 0 ORDER BY last_opened_ms DESC LIMIT :lim");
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
    if (!q.exec(QString::fromUtf8(kLibrarySelect) + " WHERE is_pinned = 1 ORDER BY last_opened_ms DESC")) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    std::vector<domain::LibraryEntry> out;
    while (q.next()) {
        out.push_back(readLibraryRow(q));
    }
    return out;
}

core::Result<std::optional<domain::LibraryEntry>> SqliteWorkspaceRepository::libraryEntry(
    const std::string& documentId) const {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare(QString::fromUtf8(kLibrarySelect) + " WHERE document_id = :id");
    q.bindValue(":id", QString::fromStdString(documentId));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    if (!q.next()) {
        return std::optional<domain::LibraryEntry>{std::nullopt};
    }
    return std::optional<domain::LibraryEntry>{readLibraryRow(q)};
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

core::VoidResult SqliteWorkspaceRepository::setThumbnailRef(
    const std::string& documentId,
    const std::string& thumbnailRef) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("UPDATE library_entries SET thumbnail_ref = :t WHERE document_id = :id");
    q.bindValue(":t", QString::fromStdString(thumbnailRef));
    q.bindValue(":id", QString::fromStdString(documentId));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::VoidResult SqliteWorkspaceRepository::setLastReadPage(const std::string& documentId, int pageIndex) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("UPDATE library_entries SET last_read_page = :p WHERE document_id = :id");
    q.bindValue(":p", pageIndex);
    q.bindValue(":id", QString::fromStdString(documentId));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::VoidResult SqliteWorkspaceRepository::setFolderRoot(const std::string& documentId, const std::string& folderRoot) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("UPDATE library_entries SET folder_root = :f WHERE document_id = :id");
    q.bindValue(":f", QString::fromStdString(folderRoot));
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
    for (const char* sql : {
             "DELETE FROM reading_positions WHERE document_id = :id",
             "DELETE FROM bookmarks WHERE document_id = :id"}) {
        QSqlQuery cleanup(db);
        cleanup.prepare(sql);
        cleanup.bindValue(":id", QString::fromStdString(documentId));
        if (!cleanup.exec()) {
            return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, cleanup.lastError().text().toStdString()));
        }
    }
    return {};
}

core::VoidResult SqliteWorkspaceRepository::addIndexedFolder(const std::string& path) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("INSERT INTO indexed_folders (path, added_at_ms) VALUES (:p, :t) "
              "ON CONFLICT(path) DO NOTHING");
    q.bindValue(":p", QString::fromStdString(path));
    q.bindValue(":t", QDateTime::currentMSecsSinceEpoch());
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::VoidResult SqliteWorkspaceRepository::removeIndexedFolder(const std::string& path) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("DELETE FROM indexed_folders WHERE path = :p");
    q.bindValue(":p", QString::fromStdString(path));
    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    return {};
}

core::Result<std::vector<std::string>> SqliteWorkspaceRepository::indexedFolders() const {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    if (!q.exec("SELECT path FROM indexed_folders ORDER BY added_at_ms ASC")) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }
    std::vector<std::string> out;
    while (q.next()) {
        out.push_back(q.value(0).toString().toStdString());
    }
    return out;
}

core::VoidResult SqliteWorkspaceRepository::saveReadingPosition(const domain::ReadingPosition& pos) {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare(R"(
        INSERT INTO reading_positions
            (document_id, page_index, scroll_offset_y, zoom_factor, zoom_mode, view_mode, rotation, background, updated_at_ms)
        VALUES
            (:id, :page, :scroll, :zoom, :zmode, :vmode, :rot, :bg, :upd)
        ON CONFLICT(document_id) DO UPDATE SET
            page_index = excluded.page_index,
            scroll_offset_y = excluded.scroll_offset_y,
            zoom_factor = excluded.zoom_factor,
            zoom_mode = excluded.zoom_mode,
            view_mode = excluded.view_mode,
            rotation = excluded.rotation,
            background = excluded.background,
            updated_at_ms = excluded.updated_at_ms
    )");
    q.bindValue(":id", QString::fromStdString(pos.documentId));
    q.bindValue(":page", pos.pageIndex);
    q.bindValue(":scroll", pos.scrollOffsetY);
    q.bindValue(":zoom", pos.zoomFactor);
    q.bindValue(":zmode", static_cast<int>(pos.zoomMode));
    q.bindValue(":vmode", static_cast<int>(pos.viewMode));
    q.bindValue(":rot", static_cast<int>(pos.rotation));
    q.bindValue(":bg", static_cast<int>(pos.background));
    q.bindValue(":upd", static_cast<qint64>(pos.updatedAtEpochMs));

    if (!q.exec()) {
        return std::unexpected(core::Error::make(core::ErrorCode::DatabaseError, q.lastError().text().toStdString()));
    }

    QSqlQuery updateEntry(db);
    updateEntry.prepare("UPDATE library_entries SET last_read_page = :page, last_opened_ms = :now WHERE document_id = :id");
    updateEntry.bindValue(":page", pos.pageIndex);
    updateEntry.bindValue(":now", static_cast<qint64>(pos.updatedAtEpochMs));
    updateEntry.bindValue(":id", QString::fromStdString(pos.documentId));
    (void)updateEntry.exec();
    return {};
}

core::Result<std::optional<domain::ReadingPosition>> SqliteWorkspaceRepository::loadReadingPosition(
    const std::string& documentId) const {
    QSqlDatabase db = QSqlDatabase::database(QString::fromStdString(connectionName_));
    QSqlQuery q(db);
    q.prepare("SELECT document_id, page_index, scroll_offset_y, zoom_factor, zoom_mode, view_mode, rotation, background, updated_at_ms FROM reading_positions WHERE document_id = :id");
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
    const int background = q.value(7).toInt();
    pos.background = (background >= 0 && background <= 2)
        ? static_cast<core::ReadingBackground>(background)
        : core::ReadingBackground::Light;
    pos.updatedAtEpochMs = q.value(8).toLongLong();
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
