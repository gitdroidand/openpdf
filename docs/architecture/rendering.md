# Rendering Pipeline

## 1. Responsibilities

The rendering module has three distinct responsibilities:

1. Convert document page sizes and view preferences into page geometry.
2. Schedule bitmap rendering away from the GUI event path.
3. Reuse rendered results while keeping memory consumption bounded.

It does not parse PDF files itself; it consumes `IPdfDocument` and `IPdfPage`.

## 2. Layout calculation

`PageLayoutEngine` is a geometry component. Its inputs include:

- Page sizes in PDF points.
- Viewport dimensions in pixels.
- View mode.
- Zoom mode and zoom factor.
- Rotation.
- Page spacing and margins.
- DPI.

It calculates effective zoom, total content size, and a rectangle for each page. It can identify visible pages for a viewport rectangle, resolve the primary page at a scroll position, and return a page rectangle by index.

Keep layout math deterministic and independent of QWidget painting. The UI can use the resulting rectangles to position and paint page surfaces.

## 3. Render request

A `RenderRequest` contains:

- A `RenderCacheKey`.
- A shared `IPdfDocument` owner.
- Engine-neutral `RenderOptions`.
- Integer priority (higher values are more urgent).
- A completion callback receiving the key and a `core::Result<RenderedBitmap>`.

The scheduler uses a priority queue. Equal-priority jobs preserve enqueue order through a sequence number. The default worker count is two; the constructor enforces a minimum of one worker.

## 4. Cache identity

The current `RenderCacheKey` includes:

| Field | Purpose |
|---|---|
| `documentId` | Separates documents |
| `pageIndex` | Identifies the page |
| `scalePercent` | Render scale |
| `dprPercent` | Device pixel ratio |
| `rotation` | Page orientation |
| `background` | Reader background |
| `isThumbnail` | Separates thumbnail and reader output |

When a new rendering parameter changes the resulting pixels, update the key and its hash/equality behavior. A cache key that omits a pixel-affecting input can return visually incorrect stale output.

## 5. LRU memory policy

`RenderCache` defaults to a 256 MiB budget when constructed with no explicit size. It tracks bitmap byte cost and uses a mutex to protect its index and LRU list.

- Cache hits return the stored bitmap and update recency.
- Insertions update accounting.
- Old entries are evicted when the configured budget is exceeded.
- Callers can invalidate one document or clear the cache.
- The memory budget can be changed at runtime.

The cache is an optimization, not persistent storage. A cache miss must remain a normal and correct path.

## 6. Worker execution

The worker loop:

1. Waits for queued work or shutdown.
2. Pops the highest-priority request.
3. Skips a job already marked cancelled.
4. Resolves the requested page from the document.
5. Calls `IPdfPage::render` with the request options and cancellation flag.
6. Inserts successful bitmaps into the cache.
7. Invokes the completion callback.

The scheduler checks the cache before enqueuing a new job. Duplicate queued/in-flight keys are not enqueued again. Completed, cancelled, and failed jobs are removed from in-flight tracking. Callbacks run outside the scheduler lock, and shutdown joins all workers.

## 7. Cancellation caveat

The current implementation has an important limitation:

- `cancelAll()` clears queued jobs and marks active cancellation flags.
- `cancelDocument(documentId)` is scoped to the requested document and cancels its queued and active work.
- `cancelDocumentExcept(documentId, keep, preserveThumbnails)` retains explicitly listed requests and can preserve thumbnail jobs.
- Cancellation is cooperative: PDFium cannot interrupt an in-progress `FPDF_RenderPageBitmap` call, so its result is discarded after the call returns.
- Completion callbacks may run on worker threads. UI consumers must marshal updates to the GUI thread using Qt queued connections or an equivalent safe handoff.

Do not rely on `cancelDocument` for per-document isolation until its implementation is corrected and covered by tests.

## 8. Shutdown and lifetime

The scheduler destructor sets the stopping state, marks active jobs cancelled, wakes workers, and joins the worker threads. Owners must ensure that the scheduler is destroyed before objects captured by callbacks become invalid.

Avoid callbacks that directly touch widgets from worker threads. Keep document owners alive until the job finishes or is cancelled and drained.

## 9. Performance rules

- Render visible pages at a higher priority than prefetch work.
- Avoid queuing duplicate keys.
- Keep bitmap memory bounded.
- Include device pixel ratio in render identity.
- Do not render every page eagerly on document open.
- Prefer viewport-driven rendering and limited adjacent-page prefetch.
- Measure before increasing worker count; PDF rendering can be CPU- and memory-intensive.

## 10. Tests

Cover layout geometry, zoom modes, rotation, visible-page selection, LRU eviction, memory accounting, duplicate suppression, priority ordering, cancellation, callback thread behavior, and shutdown with pending work.
