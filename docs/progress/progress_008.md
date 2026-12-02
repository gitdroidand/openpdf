# Progress Report 008 — Reader Core Architecture & Performance

## Implemented & Verified

1. **Indexed page layout and virtualization**
   - Rewrote `PageLayoutEngine` (`src/rendering/.../PageLayoutEngine.{hpp,cpp}`):
     continuous mode builds page rectangles plus an ascending bottom-edge prefix
     array; visible-page and primary-page lookups use binary search and
     `pageRect()` uses a page→item index. Non-continuous modes lay out only the
     current spread.
   - Added `ViewMode::CoverPage` (appended to the enum to preserve existing
     numeric values): page 0 alone, then 1–2, 3–4, …
   - Added `ScrollAnchor` (`pageIndex` + fraction) and
     `configure(config, viewport, sizes)` for a single opening layout pass.
   - `DocumentCanvas` no longer creates per-page widgets; it paints only visible
     pages and requests their bitmaps.

2. **Rendering scheduler and cache**
   - `RenderScheduler` now has bounded workers, priority ordering, FIFO within a
     priority, request deduplication, per-document cancellation
     (`cancelDocument`), selective cancellation
     (`cancelDocumentExcept` with thumbnail preservation), per-key cancellation,
     in-flight/queued queries, and a shutdown path that cancels and joins.
   - Fixed the previous limitation where document cancellation could affect
     unrelated active jobs: cancellation now matches `key.documentId`.
   - `RenderCache` stores `shared_ptr<const RenderedBitmap>`; `getShared()` /
     `putShared()` avoid pixel copies. LRU eviction uses real pixel bytes against
     a configurable budget (256 MiB default); oversized bitmaps are not stored.
     Added `invalidatePage()`.

3. **PDFium safety and search**
   - Added RAII wrappers for document, page, text page, bitmap, and search
     handles; every success and failure path releases native resources.
   - Centralized UTF-16↔UTF-8 conversion in `core::Unicode`, including surrogate
     pairs, lone-surrogate replacement, and null-terminated buffers.
   - Added bulk `IPdfDocument::pageSizes()` and per-page cancellable
     `searchPage(page, SearchOptions, flag)` with match text, context snippet,
     and up to 64 bounding boxes.
   - Validate page indices, finite/positive scale and DPI, and bitmap dimension
     and total-pixel limits before allocating. Cancellation is checked before
     load, after load, after render, and before publish.

4. **Reader UI decomposition**
   - `PageListModel`: `QAbstractListModel` with one row per page, lazy thumbnail
     requests through the shared cache/scheduler, and no `QListWidgetItem`
     explosion for large documents.
   - `SearchController`: `QtConcurrent` background search with generation
     numbers, cancellation, per-page incremental batches, and safe document
     replacement/destruction.
   - `ReaderSession`: single debounce timer (600 ms) for reading-position saves;
     immediate flush on tab/document close.
   - `AsyncLifetime`: guards queued worker→UI callbacks against destroyed
     widgets.
   - `ReaderView` wires these together and restores view mode, zoom, rotation,
     background, page, and scroll offset; search navigation shows highlights via
     `DocumentCanvas`.

5. **Persistence**
   - `ReadingPosition` gained `background`.
   - `SqliteWorkspaceRepository` stores `background`, reads/writes
     `scroll_offset_y` and `rotation`, and migrates older databases with
     `ALTER TABLE reading_positions ADD COLUMN background INTEGER NOT NULL DEFAULT 0`.
   - `ReaderView` now actually saves `scrollOffsetY` (previously omitted) and
     restores rotation and background (previously not restored).

6. **Tests and docs**
   - New `tests/unit/test_reader_services.cpp`: Unicode, 100,000-page layout
     with binary-search validation, Cover Page, anchors, cache sharing and
     invalidation, per-document cancellation, deduplication, shutdown with an
     active job, async search delivery/cancellation, lazy thumbnails, and search
     after external document release.
   - Extended `tests/integration/test_workspace_engine.cpp`: full
     reading-position round trip and legacy-schema migration.
   - Added `docs/architecture/reader.md`; updated `overview.md` and
     `pdf-engine.md`.

## Validation

- Build: `cmake --build build/mingw64-debug` — success.
- Tests: `ctest --test-dir build/mingw64-debug --output-on-failure` — 7/7
  passed (`test_core_rendering`, `test_reader_services`, `test_platform`,
  `test_library_model`, `test_workspace_engine`, `test_library_milestone`,
  `test_ui_flows`).
- Layout benchmark assertions: the test measures a 100,000-page continuous
  layout (must finish under 2 s) and 10,000 viewport queries (must finish
  under 1 s) with `QElapsedTimer`.

## Known Limitations

- PDFium cannot cancel an in-progress `FPDF_RenderPageBitmap`; cancellation is
  honored before and after that call.
- Search highlighting displays the selected match's page; simultaneous
  multi-page highlighting is not implemented.
- Search text is re-extracted per search; there is no persistent text cache.
- Continuous relayout remains `O(n)` when zoom/viewport/rotation changes; only
  per-frame lookups are `O(log n)`.


## Milestone 008.1 — Reader Reliability Fixes

- Search cancellation no longer waits for a superseded QtConcurrent task on the GUI thread. The controller retains outstanding futures and drains them during destruction; each task retains its own shared document owner.
- Search failures emit the failure signal without a subsequent completion signal that could replace the error message with a successful match count.
- ReaderView now obtains page dimensions once per document open and passes the same validated vector to the canvas and thumbnail model, avoiding duplicate full-document PDFium size queries.
- PDFium render allocation is capped at 64 MiB per bitmap and 12,000 pixels per dimension. Allocation-size multiplication is checked and allocation failure is mapped to the shared out-of-memory error.
- Restored the architecture documentation index and the module-boundary, rendering, persistence/library, platform, and testing reference pages; README now links to the full documentation set.
- Validation status: source changes committed. A fresh local MinGW build and CTest run have not been performed in this environment; CI status must be checked after the push.
