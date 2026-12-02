# Library, Indexing, and Persistence

## 1. Responsibilities

The Library is the application's local catalog of PDF files and reading state. It is not a copy of the user's documents. The source PDF remains at its filesystem path; SQLite stores application metadata and references to cached assets.

The current implementation is split between:

- `LibraryService` in `src/workspace`: library workflows, registration, scanning, metadata inspection, and thumbnail generation.
- `SqliteWorkspaceRepository` in `src/infrastructure`: database schema and SQL operations.
- `SettingsService`: user preferences through `QSettings`.
- Domain models: persistent data represented as C++ value types.

## 2. Database location

At startup, `app/main.cpp` uses Qt's `QStandardPaths::AppLocalDataLocation` and creates:

- `workspace.db` — SQLite workspace database.
- `thumbnails/` — PNG thumbnail cache directory.

The exact absolute path is platform- and user-dependent. Do not hard-code it in application code or documentation.

## 3. Current schema

The repository currently creates these tables:

| Table | Purpose | Important fields |
|---|---|---|
| `library_entries` | Indexed PDF catalog | document ID, path/name/title, size, page count, pin/availability, timestamps, PDF metadata, folder root, thumbnail reference, last-read page |
| `reading_positions` | Reader restoration state | page index, scroll offset, zoom factor/mode, view mode, rotation, update timestamp |
| `bookmarks` | User bookmarks | bookmark ID, document ID, page index, title, creation time |
| `indexed_folders` | User-selected scan roots | normalized folder path, added timestamp |

The repository currently declares schema version 7 using `PRAGMA user_version`. Its compatibility mechanism includes additive column checks through `ensureColumn`. Treat the actual migration code as authoritative when changing the schema.

## 4. Document identity

`DocumentIdentity::computeId` derives an application identity from a file. The library uses that identity as the primary key rather than relying on a filename alone.

The identity implementation is based on sampled file content and file information; it is not a cryptographic authenticity proof and should not be used as a security boundary.

When importing or scanning, the service also has logic to preserve an existing library identity for a likely rename when the old path is missing and file size plus modification time match. This is a heuristic, not a guaranteed filesystem-level identity across every move or copy.

## 5. Folder registration and scanning

Folder roots are user-selected and persisted in SQLite. A compatibility path migrates older folder preferences from QSettings when the repository has no registered roots.

`scanFoldersAsync`:

1. Runs enumeration through `QtConcurrent::run`.
2. Walks registered roots recursively.
3. Selects files matching `.pdf` and `.PDF`.
4. Avoids following symbolic links in the current iterator configuration.
5. Computes document identity and compares known entries.
6. Reuses unchanged entries when file size, modification timestamp, known page count, and thumbnail freshness permit.
7. Inspects changed/new files and may open them through the configured engine to read metadata/page count and generate a thumbnail.
8. Returns a `ScanResult` containing entries, successfully scanned roots, unavailable roots, counts, errors, and cancellation state.

The worker does not write scan results to SQLite. The caller must pass the result to `synchronizeScanResult` on the repository-owning thread.

### Reconciliation behavior

For successfully scanned roots, synchronization upserts discovered entries and removes library records whose source files are no longer present under those roots. For unavailable roots, records are marked unavailable rather than pruned.

Removing a registered folder detaches its documents from that folder's provenance; it does not delete the PDF files or automatically remove those library entries.

A scan is not an atomic filesystem snapshot. Files can change while enumeration is in progress. Preserve error reporting and allow later reconciliation.

## 6. Metadata and failure handling

A PDF may omit metadata or contain malformed values. Empty metadata is valid and must not be replaced with invented author/title/date values.

If engine inspection fails during indexing, the service can still keep the file discoverable with filesystem-derived information and report an inspection error. Opening the document later can provide the more direct failure message.

## 7. Thumbnail storage

Thumbnails are stored as PNG files in the application data thumbnail directory. SQLite stores a filename/reference, not the image bytes.

The current thumbnail generator:

- Renders the first page through the engine abstraction.
- Targets a width around 360 pixels, with a bounded scale.
- Writes a temporary PNG and renames it into place.
- Reuses an existing thumbnail when its modification time is at least as recent as the PDF file.

Thumbnail generation is coupled to document inspection during the scan worker in the current implementation. Do not describe it as a separate dedicated thumbnail queue unless that architecture is introduced later.

## 8. Reading state and bookmarks

Reading positions are stored per document, including page, scroll offset, zoom factor, zoom mode, view mode, rotation, and update time. Bookmarks are separate records linked by document ID.

The library entry also contains a last-read page field for quick library display. Keep the detailed reading-position record as the authoritative restoration state.

## 9. Settings

`SettingsService` stores presentation preferences and workspace options through QSettings. Current API includes theme, reading background, left/right panel visibility, indexed folders (legacy mirror), library view mode, sorting criteria/direction, and whether PDF-handler registration was attempted.

Do not put document catalog records into QSettings; use SQLite for those.

## 10. Data safety and migrations

- Never delete the source PDF when removing a library record.
- Use parameterized SQL for values.
- Preserve existing records when adding columns.
- Keep schema changes backward-compatible where possible.
- Add migration tests using a database created by the previous schema.
- Avoid running repository operations on the scan worker thread.
- Treat thumbnail files as rebuildable cache artifacts.
- Keep database errors visible to callers rather than silently pretending persistence succeeded.

## 11. Known limitations to track

The current schema version marker is 7, and the migration implementation is additive. Before introducing destructive or multi-step schema changes, add explicit transactional migration handling and tests. The folder scan and watcher are separate mechanisms; filesystem watcher events should trigger reconciliation rather than being treated as a complete authoritative change log.
