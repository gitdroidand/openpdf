# Vellum

Professional PDF Reader and Document Workspace built with C++23, Qt 6 Widgets, CMake, and Ninja.

## Current Status

- Modular monolith architecture with independent core, domain, engine, rendering, infrastructure, workspace, application, UI, and executable modules.
- PDFium is integrated behind `IPdfEngine`/`IPdfDocument`/`IPdfPage` abstractions.
- Qt 6 Widgets provides the desktop UI and theme system.
- SQLite through Qt SQL persists library entries, reading positions, and bookmarks.
- Page rendering uses a background worker scheduler and memory-bounded LRU cache.

## Architecture Summary

```text
Qt UI -> Application -> Engine Abstraction -> PDFium Adapter -> PDFium DLL
                    -> Library/Workspace
                    -> SQLite Repository
                    -> Render Cache/Scheduler
```

Detailed module and runtime descriptions are available in:

- [Architecture documentation index](docs/architecture/README.md)
- [System overview](docs/architecture/overview.md)
- [Module boundaries](docs/architecture/module-boundaries.md)
- [PDF engine integration](docs/architecture/pdf-engine.md)
- [Rendering pipeline](docs/architecture/rendering.md)
- [Library and persistence](docs/architecture/persistence-and-library.md)
- [Platform integration](docs/architecture/platform-integration.md)
- [Testing strategy](docs/architecture/testing.md)
- [Reader subsystem](docs/architecture/reader.md)
- [Dependency licensing](docs/licensing/dependencies.md)

## Build

The project is cross-platform. Set `CMAKE_PREFIX_PATH` to the Qt installation/prefix for the active platform.

### Windows - local MinGW

```powershell
$env:CMAKE_PREFIX_PATH="C:/Qt/6.12.0/mingw_64"
$env:PATH="C:/Qt/Tools/mingw1310_64/bin;$env:PATH"
cmake --preset mingw64-debug
cmake --build --preset mingw64-debug
ctest --preset mingw64-debug --output-on-failure
```

Portable preset names are `windows-mingw64-debug`, `windows-mingw64-release`, `linux-debug`, `linux-release`, `macos-debug`, and `macos-release`.

### Linux

```bash
export CMAKE_PREFIX_PATH=/path/to/qt6
cmake --preset linux-debug
cmake --build --preset linux-debug
ctest --preset linux-debug --output-on-failure
```

### macOS

```bash
export CMAKE_PREFIX_PATH=/path/to/qt6
cmake --preset macos-debug
cmake --build --preset macos-debug
ctest --preset macos-debug --output-on-failure
```

GitHub Actions builds Vellum on Windows, Linux, and macOS for every push and pull request. Workflow definitions are in `.github/workflows/build-windows.yml` and `.github/workflows/build-unix.yml`.

### Self-contained runtime distribution

CI installs the application into a dedicated distribution directory rather than uploading the raw CMake build tree:

- Windows: `bin/Vellum.exe`, Qt DLLs, `pdfium.dll`, MinGW runtime DLLs, and Qt plugins.
- Linux: `bin/Vellum`, Qt/PDFium shared libraries under `lib/`, and Qt plugins under `plugins/`.
- macOS: `Vellum.app` with Qt and PDFium runtime dependencies bundled inside.

For a local Linux distribution, after configuring and building:

```bash
cmake --install build/linux-debug --prefix dist/Vellum
./dist/Vellum/bin/Vellum
```

The distribution is intended to run without requiring the same Qt 6.12 installation used to build it; ordinary operating-system platform dependencies may still be required.

## Test

```powershell
ctest --preset mingw64-debug --output-on-failure
```

The suite contains:

- Unit tests for core types, layout, cache, and scheduler behavior.
- Integration tests for real PDFium operations and SQLite/library workflows.
- UI tests for launch and theme behavior.

## PDFium Dependency

The project uses the pinned `bblanchon/pdfium-binaries` release `chromium/8179` (`160.0.8179.0`) for Windows x64. PDFium is dynamically linked and deployed at build time together with required Qt and MinGW runtime dependencies.

## License

Vellum is licensed under the **GNU Affero General Public License v3.0 only (AGPL-3.0-only)**. You may use, study, modify, and redistribute Vellum under the terms of this license. If you modify Vellum and make it available for users to interact with over a network, the AGPL-3.0 network-source provision applies.

The complete license text is available in [`LICENSE`](LICENSE). Third-party dependencies remain subject to their own respective licenses; see [Dependency licensing](docs/licensing/dependencies.md).
