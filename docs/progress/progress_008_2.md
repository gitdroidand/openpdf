# Milestone 008.2 — Asynchronous Page Geometry

## Scope

Remove document-wide page-geometry extraction and O(n) layout construction from the Reader GUI thread.

## Changes

- `ReaderView::loadSession()` no longer calls `IPdfDocument::pageSizes()`. It passes the opened document directly to the canvas and page model.
- `PageListModel` no longer stores or requests a complete page-size vector. Thumbnail rendering uses a fixed target scale; PDFium preserves the actual page aspect ratio.
- `DocumentCanvas` retrieves page sizes on a QtConcurrent worker and constructs the `PageLayoutEngine` snapshot on a worker. The completed layout is installed on the GUI thread by moving its owned vectors.
- Layout rebuilds after zoom, rotation, view-mode, and viewport changes also run on workers. A 40 ms debounce coalesces rapid resize/zoom events.
- Document and layout generation counters suppress stale asynchronous results. Each geometry task retains a shared document owner, and UI callbacks are guarded by `AsyncLifetime`.
- Navigation to a page and saved horizontal/vertical scroll offsets are retained while the initial layout is being prepared.
- Added a unit test verifying that page geometry is not requested by `PageListModel` and that `DocumentCanvas` retrieves it off the GUI thread.

## Important limitation

This milestone implements asynchronous bulk geometry, not true per-page lazy geometry. Exact continuous-page offsets and Fit Width currently require dimensions for every page. A genuinely lazy implementation needs estimated page extents, an indexed prefix-sum structure (e.g. a Fenwick tree), and scroll-anchor correction as real page dimensions arrive. That redesign is intentionally not claimed as complete here.

## Validation

- Source and regression tests committed.
- A fresh local MinGW build and CTest run have not been performed in this environment.
