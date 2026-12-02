# Module Boundaries and Responsibilities

This page maps the current CMake libraries to their intended responsibilities. Target names are taken from the repository's CMake configuration; source paths are shown where they are useful for navigation.

## 1. CMake target map

| Target | Source area | Responsibility |
|---|---|---|
| `openpdf_core` | `src/core` | Shared error/result types, primitive geometry and document types, logging |
| `openpdf_domain` | `src/domain` | PDF metadata, library entries, bookmarks, reading positions, outline/search/attachment models |
| `openpdf_engine_abstractions` | `src/engine/abstractions` | Stable engine-facing interfaces and render value types |
| `openpdf_engine_pdfium` | `src/engine/pdfium` | Concrete PDFium adapter |
| `openpdf_rendering` | `src/rendering` | Page layout calculation, render scheduling, memory-bounded bitmap cache |
| `openpdf_infrastructure` | `src/infrastructure` | SQLite workspace repository, QSettings, document identity |
| `openpdf_platform` | `src/platform` | Native dialogs, filesystem watcher, file association, Recycle Bin and single-instance support |
| `openpdf_workspace` | `src/workspace` | Library registration, folder scanning, metadata inspection, thumbnail generation |
| `openpdf_application` | `src/application` | Application use cases and coordination, currently including document opening and reading state |
| `openpdf_ui` | `ui` | Main window, Home/Library presentation, Reader widgets, theme and icons |
| `app` | `app` | Executable entry point and dependency composition |

## 2. Core

Core contains types that are reused across modules without depending on the presentation layer. The current public headers include:

- `openpdf/core/Error.hpp`
- `openpdf/core/Types.hpp`
- `openpdf/core/Logger.hpp`

Use `core::Result<T>` and `core::VoidResult` for operations that can fail in expected ways. Keep error codes stable enough for callers to make decisions, while keeping detailed messages suitable for diagnostics.

Core must not contain PDFium handles, QWidget subclasses, SQL queries, or operating-system registry code.

## 3. Domain

Domain models describe application concepts independently of their storage and presentation. Examples include:

- `DocumentMetadata`
- `OutlineItem` and other document structures
- `LibraryEntry`
- `Bookmark`
- `ReadingPosition`

`LibraryEntry` includes the document identity and path, display metadata, pin/availability flags, timestamps, optional PDF metadata, folder provenance, thumbnail reference, and last-read page.

Domain objects should not know whether their values came from PDFium, SQLite, the filesystem, or a widget.

## 4. Engine contracts and adapter

The abstraction target defines:

- `IPdfEngine`: engine identity/availability and document opening.
- `IPdfDocument`: page count, metadata, page access, outline, attachments, and text search.
- `IPdfPage`: page identity/size, bitmap rendering, and text extraction.
- `RenderOptions` and `RenderedBitmap`: engine-neutral render input/output values.

The PDFium target implements these contracts. Only this adapter should include PDFium headers.

## 5. Rendering

Rendering is deliberately separate from the UI and engine adapter:

- `PageLayoutEngine` calculates page rectangles and visible pages for continuous/single/two-page view modes and zoom policies.
- `RenderScheduler` runs prioritized jobs on worker threads and reports completion through callbacks.
- `RenderCache` stores rendered bitmaps under a bounded LRU policy.

Rendering consumes engine abstractions. It does not own document persistence or library indexing.

## 6. Infrastructure

Infrastructure provides concrete technical mechanisms:

- `SqliteWorkspaceRepository` persists library entries, indexed folders, reading positions, and bookmarks.
- `SettingsService` persists user preferences with `QSettings`.
- `DocumentIdentity` derives a stable application identity from a file.

Keep SQL and QSettings details inside this module. Callers should use repository/service methods rather than issuing SQL directly.

## 7. Workspace

`LibraryService` is the library use-case boundary. It coordinates document identity, file inspection, PDF engine metadata, thumbnail generation, folder enumeration, and repository operations.

A folder scan returns a `ScanResult`; the caller later commits/synchronizes it on the repository-owning thread. This avoids using the SQLite connection from the scan worker.

Workspace is not the UI model. UI models may transform library entries for display, but should not become the persistent source of truth.

## 8. Platform

The platform module contains interfaces and adapters for host operating-system services. Public contracts include native file/folder dialogs, filesystem watching, file association, Recycle Bin operations, command-line parsing, and single-instance routing.

The current source contains a Windows backend and a stub backend. A stub is a deliberate unsupported implementation, not evidence that every platform feature is implemented on Linux or macOS.

## 9. Application

Application services coordinate workflows across modules. `DocumentService` currently opens documents, creates an `OpenedDocumentSession`, and delegates reading-position and bookmark persistence.

Do not move PDFium-specific code or SQL statements into application services.

## 10. UI and executable

The UI owns widgets, event handling, visual state, and presentation models. It should call application/workspace/platform contracts rather than implement persistence or PDF engine operations itself.

The `app` target is the composition root. It constructs concrete implementations and injects them into the main window and services.

## 11. Dependency review rules

When adding a dependency:

1. Add it to the narrowest CMake target that needs it.
2. Avoid linking UI libraries into core/domain.
3. Do not expose PDFium headers from public application or UI headers.
4. Do not spread platform `#ifdef` branches across unrelated modules.
5. Prefer value types and interfaces at cross-module boundaries.
6. Keep tests able to instantiate services with temporary paths and controlled dependencies.
