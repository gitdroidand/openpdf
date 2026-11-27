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
- Metadata
- Page bitmap rendering
- Text extraction
- Outline/bookmarks
- Attachments
- Text search
- Password handling

## Dependencies and Deployment

PDFium is downloaded by `cmake/FetchPdfium.cmake` and discovered through `third_party/pdfium/PDFiumConfig.cmake`. The PDFium DLL and MinGW/Qt runtime dependencies are deployed beside the executable by `cmake/DeployRuntime.cmake`.

The Debug and Release dependency policies and PDFium licensing obligations are documented in `docs/licensing/dependencies.md`.
