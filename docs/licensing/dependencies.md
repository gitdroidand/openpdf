# Third-Party Dependencies & Licensing Matrix

| Dependency | Version / Commit | License | Debug Linkage | Release Linkage | Runtime DLLs | Notes / Obligations |
|---|---|---|---|---|---|---|
| **Qt 6** (`Core`, `Gui`, `Widgets`, `Sql`, `Concurrent`, `Test`) | `6.12.0` (`mingw_64`) | LGPLv3 / GPLv3 | Dynamic | Dynamic | `Qt6Core.dll`, `Qt6Gui.dll`, `Qt6Widgets.dll`, `Qt6Sql.dll`, `Qt6Concurrent.dll`, plugins (`platforms/qwindows.dll`, `sqldrivers/qsqlite.dll`) | Kept dynamic in Release to comply with LGPLv3 relinking obligations. |
| **PDFium** (`bblanchon/pdfium-binaries`) | `chromium/8179` (`160.0.8179.0`) | BSD-3-Clause / Apache-2.0 | Dynamic | Dynamic | `pdfium.dll` | Distributed with `third_party/pdfium/LICENSE`. |
| **SQLite** (via `Qt6::Sql` `QSQLITE` driver) | Bundled with Qt 6.12.0 | Public Domain | Dynamic (via `qsqlite.dll`) | Dynamic (via `qsqlite.dll`) | `sqldrivers/qsqlite.dll` | Loaded dynamically by `Qt6::Sql`. |
| **MinGW-w64 Runtime** | GCC `13.1.0` | GPLv3 + GCC Runtime Library Exception | Dynamic | Dynamic | `libstdc++-6.dll`, `libgcc_s_seh-1.dll`, `libwinpthread-1.dll` | Deployed automatically alongside executables. |
