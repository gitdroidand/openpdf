# Architecture Overview

OpenPDF Suite is a **modular monolith** implemented in C++23. Modules are linked into one application, but they follow stable dependency boundaries and do not expose implementation details of lower modules.

## Dependency Direction

```text
app
 └── ui
      └── application
           ├── workspace
           ├── infrastructure
           └── engine abstractions
                └── rendering
                     └── domain
                          └── core
```

The UI and application layers must not include PDFium headers or call PDFium functions directly.

## Modules

- `openpdf_core`: shared error model (`Error`, `Result<T>`), primitive types, and logging.
- `openpdf_domain`: engine-independent document, bookmark, reading-position, library, outline, search, and attachment models.
- `openpdf_engine_abstractions`: `IPdfEngine`, `IPdfDocument`, `IPdfPage`, `RenderedBitmap`, and `RenderOptions`.
- `openpdf_engine_pdfium`: PDFium adapter implementing the engine abstraction. It owns PDFium document/page state and translates PDFium errors into `core::Error`.
- `openpdf_rendering`: continuous/single/two-page/cover-page layout with binary-search viewport queries, memory-bounded LRU cache, and prioritized asynchronous worker rendering with per-document cancellation.
- `openpdf_infrastructure`: content-sampled document identity, `QSettings`, and SQLite workspace persistence.
- `openpdf_workspace`: library indexing, thumbnail creation, recent/pinned documents, and availability checks.
- `openpdf_application`: orchestration between engine, workspace, repository, and UI.
- `openpdf_ui`: theme, icons, home screen, reader canvas, navigation, and main window. The reader pieces are documented in [reader.md](reader.md).
- `app`: executable entry point and dependency composition.

## Runtime Flow

1. `DocumentService` receives an open-document request.
2. It computes a document identity and delegates PDF loading to `IPdfEngine`.
3. `PdfiumEngine` creates a PDFium-backed `IPdfDocument`.
4. `ReaderView`/`DocumentCanvas` request layouts and pages through `IPdfDocument` and `IPdfPage` only; bulk page sizes come from `IPdfDocument::pageSizes()`.
5. `RenderScheduler` performs prioritized rendering off the UI thread, deduplicating requests and cancelling only obsolete keys of the same document.
6. `RenderCache` stores bitmaps behind shared pointers using document, page, scale, DPR, rotation, background, and thumbnail dimensions.
7. `SearchController` searches pages asynchronously through `IPdfDocument::searchPage()` and reports incremental results.
8. `ReaderSession` debounces reading-position writes; `SqliteWorkspaceRepository` persists page, scroll offset, zoom, view mode, rotation, and background.

## Testing Layers

- Unit tests: core result types, Unicode conversion, large-document layout and binary-search lookup, cache eviction/accounting, scheduler deduplication/cancellation/shutdown, async search, lazy thumbnails.
- Integration tests: real PDFium opening/rendering/search, SQLite persistence and schema migration, identity, and library scanning.
- UI tests: main-window launch and theme switching.

This separation permits replacing PDFium later without changing UI or application code, while preserving the public engine and domain contracts.
