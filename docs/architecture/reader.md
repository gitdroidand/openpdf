# Reader Subsystem

The reader is split into independent pieces with narrow responsibilities. The
UI never talks to PDFium and never performs document-wide work on the GUI
thread.

```text
ReaderView (presentation, user actions)
 ├── DocumentCanvas        viewport, painting, scroll/zoom interaction
 │    ├── PageLayoutEngine geometry only, no widgets
 │    └── RenderScheduler  background rendering, per-document cancellation
 │         └── RenderCache memory-bounded LRU of shared bitmaps
 ├── PageListModel        lazy QAbstractListModel page navigator
 ├── SearchController     asynchronous per-page text search
 └── ReaderSession        debounced reading-position persistence
```

## Component Responsibilities

### PageLayoutEngine

Pure geometry, no Qt and no rendering.

- **Continuous mode**: all pages are laid out once when the configuration
  changes (`O(n)`), storing each page rectangle plus a prefix array of page
  bottom edges. Visible-page and primary-page queries are binary searches over
  that array (`O(log n)`); `pageRect()` uses a page→item lookup table and never
  scans.
- **Single Page, Two Page, Cover Page**: only the current spread is laid out,
  so layout cost and query cost are constant regardless of document size.
  Cover Page renders page 0 alone, then pages 1–2, 3–4, … as spreads.
- Variable page sizes and rotation are handled per page; rotated dimensions are
  swapped for 90°/270°.
- Effective zoom supports Fit Width, Fit Page, and Custom, clamped to a safe
  range.
- `ScrollAnchor {pageIndex, fraction}` preserves the visual position across
  zoom, rotation, viewport resize, and view-mode changes.
- `configure()` applies page sizes, viewport, and config in one pass to avoid
  three full recalculations while opening a document.

### DocumentCanvas

A `QAbstractScrollArea`; it owns the viewport and no per-page widgets.

- Converts layout rectangles into painted page backgrounds and cached bitmaps.
- Requests render jobs for visible pages (priority 100), immediate neighbours
  (30), and direction-aware look-ahead pages (10/5).
- Computes a `RenderCacheKey` from document id, page, zoom, device pixel ratio,
  rotation, background, and thumbnail flag.
- After each viewport update it calls
  `RenderScheduler::cancelDocumentExcept(documentId, keep, /*preserveThumbnails=*/true)`
  so obsolete camera renders are dropped while page-navigator thumbnails keep
  progressing.
- Restores and reports `scrollOffsetX/Y`; emits `viewStateChanged` for the
  debounced session save.
- Queued worker callbacks go through `AsyncLifetime`, so a callback either sees
  `alive == false` or posts an event that Qt removes when the widget is gone.

### RenderScheduler

Priority queue plus a fixed worker pool (bound, not unbounded).

- Higher `priority` wins; equal priorities are serviced FIFO.
- Identical `RenderCacheKey`s are deduplicated: a key that is already queued is
  not queued twice, and an enqueue for a key that is in flight is dropped.
- `cancelDocument(documentId)` only touches jobs for that document.
- `cancelDocumentExcept(documentId, keep, preserveThumbnails)` cancels queued
  and in-flight jobs outside `keep`; thumbnails are preserved by default.
- `cancel(key)` removes one exact request. `cancelAll()` is used at shutdown.
- Each job owns a `shared_ptr<atomic_bool>` cancellation flag. Workers check it
  before rendering and the scheduler checks it again before storing results or
  invoking callbacks, so a cancelled job never publishes a bitmap.
- Completed, cancelled, and failed jobs are erased from the in-flight table, so
  the queue and tracking structures stay bounded.
- The destructor sets `stopping_`, raises every flag, notifies workers, and
  joins them, so worker code cannot outlive the scheduler.

### RenderCache

Thread-safe LRU keyed by `RenderCacheKey`.

- Bitmaps are stored as `shared_ptr<const RenderedBitmap>`. `getShared()` avoids
  copying pixels for painting; `putShared()` lets the scheduler store a result
  without an extra copy. `get()` remains for compatibility.
- Memory accounting uses actual pixel-buffer size. The budget is configurable
  (`256 MiB` by default) and eviction is LRU until the budget is satisfied.
- Bitmaps larger than the budget are not retained, but the scheduler still
  reports the render result to the caller.
- `invalidatePage()` and `invalidateDocument()` provide targeted invalidation;
  `clear()` drops everything.

### PageListModel

`QAbstractListModel` with one row per page and no per-page widgets or
`QListWidgetItem`s. `DecorationRole` returns a cached thumbnail when present;
otherwise it enqueues one shared-cache thumbnail render and returns no icon.
When the render completes the row emits `dataChanged`. A model reset cancels
its pending thumbnail keys. Page geometry is retrieved asynchronously by DocumentCanvas and never queried
by the page model. Thumbnail requests use a fixed target scale; PDFium retains
the actual page aspect ratio. This keeps model resets and document opening free
of document-wide geometry work on the GUI thread. Geometry is currently fetched
in one background pass rather than lazily per page: exact continuous-page
positions and Fit Width currently depend on knowing every page's dimensions.
The important change in this milestone is that both extraction and O(n) layout
construction happen off the GUI thread.

### SearchController

Runs background `QtConcurrent` tasks that walk pages and call
`IPdfDocument::searchPage()` with a cancellation flag, emitting each page's
matches as a batch. Starting a new search or replacing the document raises the
previous task's cancellation flag and invalidates its generation without
waiting on the GUI thread. Each task retains its own shared document owner.
Finished task handles are pruned; all outstanding tasks are drained only during
destruction. Generation checks suppress stale result and completion signals.
A search error emits `failed` and does not subsequently emit a completion that
could overwrite the error state.

### ReaderSession

Owns a single-shot `QTimer` (600 ms by default). `schedule()` replaces the
pending `ReadingPosition` and restarts the timer; `flush()`/`saveNow()` write
immediately. This keeps scrolling off the SQLite path while still saving on tab
switch and application close (both paths call `saveCurrentPosition()`).

## Rendering Lifecycle

1. `ReaderView::loadSession()` hands the document id and `IPdfDocument` to the
   canvas, page model, and search controller without querying page geometry.
2. Canvas requests page sizes on a QtConcurrent worker. Once available, it builds
   the complete layout on a worker and installs the finished layout by moving its
   owned vectors on the GUI thread. A 40 ms debounce coalesces rapid resize/zoom
   changes; superseded geometry/layout tasks are ignored by generation tokens.
   The document remains alive through each task's shared ownership.
3. `requestVisiblePages()` turns the visible/neighbour set into cache lookups
   and `RenderRequest`s.
4. A scheduler worker loads the page, validates scale/DPI/dimensions, renders
   into a BGRA buffer, and rechecks the cancellation flag.
5. The scheduler stores the bitmap via `putShared()` and invokes the callback.
6. The canvas callback posts a repaint through `AsyncLifetime`; the paint pass
   only reads `getShared()`.
7. Superseded requests are cancelled on the next viewport change.

## Thread Ownership and Synchronization

- All Qt widgets and models are touched on the GUI thread. Workers only build
  `RenderedBitmap` values and invoke callbacks; UI updates are queued.
- One PDFium document is serialized by its own `std::mutex`. PDFium pages and
  text pages are never used concurrently with another operation on the same
  document. Different documents use different mutexes and can render in
  parallel.
- PDFium handles are owned by RAII wrappers: document state closes the
  document, and page, text-page, bitmap, and search handles close on every
  return path.
- Scheduler and cache state are protected by mutexes; callbacks are invoked
  outside the scheduler lock.

## Cancellation Semantics

- Cancellation is cooperative and scoped: per request, per document, or
  document-except-key-set.
- Render cancellation is checked before loading, after loading, after
  rendering, and before publishing. PDFium has no mid-render hook, so a long
  `FPDF_RenderPageBitmap` may still finish its current call; its result is
  discarded.
- Search cancellation is checked before each page and while iterating matches.
- Cancelled jobs never write to the cache and never deliver success callbacks.

## Cache Behavior and Memory Limits

- Default budget: 256 MiB, configurable via `setMaxMemoryBytes()`.
- Eviction: least-recently-used until `currentMemoryBytes() <= maxMemoryBytes`.
- Oversized single bitmaps are not cached.
- Keys include zoom, DPR, rotation, background, and thumbnail state, so changing
  any of them selects a distinct entry rather than a stale image.
- Thumbnails use their own `isThumbnail` key space and scale.

## Persistence

`SqliteWorkspaceRepository` stores `page_index`, `scroll_offset_y`,
`zoom_factor`, `zoom_mode`, `view_mode`, `rotation`, `background`, and
`updated_at_ms`. Existing databases are upgraded in place with
`ALTER TABLE ... ADD COLUMN background INTEGER NOT NULL DEFAULT 0`; missing
columns default safely. `ReaderView::restoreReadingState()` restores view mode,
zoom, rotation, background, page, and scroll offset in that order.

## Testing and Benchmarks

`tests/unit/test_reader_services.cpp` covers Unicode conversion (including
surrogate pairs and lone surrogates), a 100,000-page layout build plus binary
search validation against brute force, Cover Page geometry, scroll anchors,
shared cache access and page invalidation, per-document cancellation,
request deduplication, scheduler shutdown with an active job, async search
delivery/cancellation, lazy thumbnails, and search surviving an external
document reset. The layout test measures build and query timings with
`QElapsedTimer`; its assertions require a 100,000-page build under 2 s and
10,000 viewport queries under 1 s.

`tests/integration/test_workspace_engine.cpp` verifies full reading-position
round-tripping and migration from a pre-`background` database schema.

## Known Limitations

- PDFium cannot abort a render call already inside `FPDF_RenderPageBitmap`;
  cancellation takes effect before and after that call.
- Search highlighting is rendered for the selected match's page. Multiple
  pages can be highlighted one at a time, not simultaneously.
- Extracted text and search results are not persisted or cached across
  searches; each search re-extracts text page by page.
- Continuous layout recalculates all page rectangles when zoom, viewport,
  rotation, or page sizes change. Initial geometry extraction and layout builds
  run off the GUI thread; viewport queries remain binary-search based.
- Page geometry is still collected as a full-document background pass. True
  per-page lazy geometry requires estimated page extents plus an indexed prefix
  structure and scroll-anchor correction; it is not implemented yet.
- A single page render is capped at 64 MiB of BGRA pixel storage and 12,000 px
  per dimension. Oversized requests fail with an out-of-memory result; callers
  should request a lower scale rather than retrying unchanged.
- Thumbnail rendering shares the scheduler pool, so a large thumbnail demand
  competes with visible-page rendering (though visible pages have higher
  priority).
