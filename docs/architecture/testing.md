# Testing Strategy

## 1. Goals

Tests should validate module contracts and user-visible workflows at the level where failures can be diagnosed. A successful compile is necessary but does not prove that persistence, rendering, shell integration, or UI behavior is correct.

The repository uses Qt Test and registers test executables with CTest when `OPENPDF_BUILD_TESTS` is enabled.

## 2. Current test targets

| CTest target | Test source | Scope |
|---|---|---|
| `test_core_rendering` | `tests/unit/test_core_rendering.cpp` | Core types and rendering layout/cache/scheduler behavior |
| `test_reader_services` | `tests/unit/test_reader_services.cpp` | Reader session, asynchronous search, lazy page model, Unicode, and large-document layout services |
| `test_platform` | `tests/unit/test_platform.cpp` | Platform service behavior and supported/unsupported paths |
| `test_library_model` | `tests/unit/test_library_model.cpp` | Library UI model behavior |
| `test_workspace_engine` | `tests/integration/test_workspace_engine.cpp` | PDFium, workspace, identity, and persistence integration |
| `test_library_milestone` | `tests/integration/test_library_milestone.cpp` | Library scanning, synchronization, metadata, and thumbnail workflows |
| `test_ui_flows` | `tests/ui/test_ui_flows.cpp` | Main UI flows using the composed application services |

The source files and CMake declarations are authoritative if this table changes.

## 3. Unit tests

Unit tests should avoid unnecessary real filesystem or engine dependencies. Cover:

- Error/result semantics and core value types.
- Page layout geometry, zoom, rotation, and visible-page selection.
- Render cache key equality, hash behavior, LRU order, memory accounting, and invalidation.
- Scheduler priority, duplicate suppression, cancellation, and shutdown.
- Platform contract behavior, including unsupported backends.
- Library model sorting, pin priority, and view-state mapping.

Use deterministic inputs and temporary directories. Do not make tests depend on a developer's personal PDF collection.

## 4. Integration tests

Integration tests verify real boundaries:

- Opening representative PDF files through the configured PDFium runtime.
- Metadata, page count, text extraction, and rendering.
- SQLite initialization and CRUD behavior.
- Schema compatibility from earlier database versions.
- Document identity and rename/reconciliation behavior.
- Folder scan results and synchronization.
- Thumbnail creation and cache freshness.
- Persistence of reading positions and bookmarks.

Tests that require PDFium binaries must run only in environments where the configured runtime is deployed.

## 5. UI tests

UI tests should exercise widget behavior through public interactions where practical:

- Main window creation.
- Home/Library states.
- Grid/list switching and sorting.
- Document selection/open flow.
- Theme changes.
- Dialog and context-menu interactions.

A headless CI test is not a substitute for manual visual inspection of layout, DPI scaling, keyboard focus, and real desktop shell integration.

## 6. Running tests

Configure and build using a repository preset, then run:

```bash
ctest --preset <preset-name> --output-on-failure
```

For example, the Windows MinGW debug preset is configured in `CMakePresets.json`. Use the exact preset names present in that file.

To build tests, keep `OPENPDF_BUILD_TESTS=ON` (the current root default).

## 7. Test data and isolation

- Use temporary directories and unique database paths.
- Do not write to the user's real application-data directory.
- Keep sample PDFs small and legally redistributable.
- Clean up temporary files even after failure.
- Avoid tests that rely on timing without synchronization primitives.
- Ensure asynchronous work is awaited before destroying repositories, documents, or widgets.

## 8. CI and platform matrix

The repository currently contains separate Windows and Unix workflow files under `.github/workflows/`. Check the workflow matrix and installed dependencies before assuming a platform is covered. A build job on a platform does not imply that every native platform service is exercised there.

## 9. Reporting validation

When reporting a change, distinguish:

- Configured.
- Compiled.
- Automated tests passed.
- Application launched.
- GUI visually inspected.
- Native OS integration manually verified.

Never claim a higher validation level based only on a lower one.
