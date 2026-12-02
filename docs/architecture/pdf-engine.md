# PDF Engine Integration

## Selected Engine

OpenPDF Suite uses **PDFium** behind the engine abstraction in `src/engine/abstractions`. PDFium is pinned to:

- Distribution: `bblanchon/pdfium-binaries`
- Release: `chromium/8179`
- Reported version: `160.0.8179.0`
- Platform: Windows x64
- Linkage: shared DLL

## Adapter

`PdfiumEngine` implements `IPdfEngine` and translates PDFium operations into OpenPDF domain and core types.

- `PdfiumDocument` implements `IPdfDocument`.
- `PdfiumPage` implements `IPdfPage`.
- PDFium errors are mapped to `core::ErrorCode`.
- Password, missing file, invalid PDF, file access, cancelled render, and out-of-memory cases use the shared error model.

## Resource Ownership

Every native handle is wrapped in a small RAII type and released on all return
paths:

- `PdfiumDocState` owns the `FPDF_DOCUMENT` and closes it exactly once when the
  last document/page owner releases it.
- `PageHandle`, `TextPageHandle`, `BitmapHandle`, and `SearchHandle` close
  `FPDF_PAGE`, `FPDF_TEXTPAGE`, `FPDF_BITMAP`, and `FPDF_SCHHANDLE`
  respectively.
- All text, metadata, bookmark, and attachment buffers are `std::vector`
  allocated per call and never outlive the PDFium call.

## Threading

PDFium is not used concurrently on one document. `PdfiumDocState` owns a mutex
that serializes operations for that document; independent documents own
independent mutexes and can be rendered by different scheduler workers. The
mutex is never removed to gain speculative parallelism.

## Validation and Cancellation

- Page indices are checked against the page count before `FPDF_LoadPage`.
- Scale and DPI must be finite and positive; computed pixel dimensions must be
  finite and positive. Each dimension is capped at 12,000 px and each BGRA
  render allocation is capped at 64 MiB before allocation. Size arithmetic is
  overflow-checked, and `std::bad_alloc` is translated to an out-of-memory
  result.
- Cancellation flags are checked before loading, after loading, after rendering,
  and before returning. PDFium provides no mid-render cancellation hook, so an
  in-progress `FPDF_RenderPageBitmap` call completes and its result is
  discarded.
- Page-size lookup validates PDFium results and falls back to US Letter for
  non-finite or non-positive sizes.

## Text Encoding

PDFium text is UTF-16LE. Conversion is centralised in
`openpdf::core::Unicode` and handles supplementary characters (surrogate pairs),
malformed lone surrogates (replaced with U+FFFD), and embedded nulls. Search
query strings are converted to a null-terminated UTF-16 buffer before calling
`FPDFText_FindStart`.

## Search Semantics

`IPdfDocument::searchPage(pageIndex, SearchOptions, cancelFlag)` is the
page-granular API used by the async UI search:

- Case sensitivity maps to `FPDF_MATCHCASE`.
- Whole-word matching maps to `FPDF_MATCHWHOLEWORD`.
- Each match reports the page index, matched text, a whitespace-normalised
  context snippet, and up to 64 bounding boxes in page points from
  `FPDFText_CountRects`/`FPDFText_GetRect`, which the canvas uses for
  highlighting.
- `maxResults` caps matches per page; cancellation is checked while iterating.
- `IPdfDocument::search()` remains as a convenience that iterates pages using
  the same page implementation.

## Bulk Page Sizes

`IPdfDocument::pageSizes()` returns every page size in one call. The PDFium
implementation uses `FPDF_GetPageSizeByIndexF`, which avoids loading ten
thousands of `FPDF_PAGE` handles while the layout engine is configured. The
abstraction provides a default implementation based on `page()`, so other
engines only override it when a bulk path is cheaper.

## Public API Boundary

No UI, application, workspace, rendering, or infrastructure source is permitted to include PDFium headers directly.

```text
MainWindow/DocumentCanvas
        |
        v
IPdfEngine / IPdfDocument / IPdfPage
        |
        v
PdfiumEngine / PdfiumDocument / PdfiumPage
        |
        v
PDFium C API
```

This boundary allows engine implementations to evolve independently of the reader UI.

## Capabilities

The adapter provides:

- Document open and close
- Page count and page size
- Bulk page sizes
- Metadata
- Page bitmap rendering
- Text extraction
- Outline/bookmarks
- Attachments
- Text search (document-wide and per page, with bounding boxes)
- Password handling

## Dependencies and Deployment

PDFium is downloaded by `cmake/FetchPdfium.cmake` and discovered through `third_party/pdfium/PDFiumConfig.cmake`. The PDFium DLL and MinGW/Qt runtime dependencies are deployed beside the executable by `cmake/DeployRuntime.cmake`.

The Debug and Release dependency policies and PDFium licensing obligations are documented in `docs/licensing/dependencies.md`.
