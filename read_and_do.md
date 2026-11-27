# OpenPDF Suite
# Major Milestone 007
# Home Screen Redesign, Persistent PDF Library & Platform Integration

This is a major product-level engineering task.

The objective is to transform the existing Home Screen into a
professional PDF Library with persistent indexing, folder-based
scanning, Grid/List presentation, document management, pinning,
and native operating-system integration.

This is not a superficial UI redesign.

The implementation must preserve the existing architecture,
extend it cleanly, and remain maintainable as OpenPDF Suite
evolves into a complete PDF productivity application.

Do not rush implementation.
Inspect the existing repository before making architectural decisions.

==================================================
PHASE 0 — LOCAL VERSION CONTROL (MANDATORY)
==================================================

Before modifying any source files:

1. Inspect the repository.
2. Check whether Git is already initialized.
3. If Git exists, preserve its history.
4. Otherwise initialize a local Git repository.
5. Do not configure GitHub or any remote repository.
6. Create or update .gitignore.

Exclude:
- Build directories
- Generated binaries
- Temporary files
- IDE-generated temporary files
- Runtime-generated caches
- Unnecessary generated artifacts

Preserve:
- Source code
- Documentation
- CMake configuration
- Dependency configuration
- Required third-party license files

Inspect the working tree before creating a checkpoint.

Create a baseline commit representing the current working state.

Record its commit hash in the milestone documentation.

Do not overwrite existing Git history.

All changes must be reversible.

==================================================
PHASE 1 — REPOSITORY & ARCHITECTURE INSPECTION
==================================================

Inspect the existing implementation of:

- HomeScreen
- MainWindow
- ReaderView
- DocumentCanvas
- LibraryService
- SqliteWorkspaceRepository
- DocumentIdentity
- SettingsService
- PDFium Engine
- Rendering infrastructure
- Existing Domain models
- Application startup
- Command-line argument handling
- Existing tests
- CMake modules and dependency configuration

Understand the current architecture before modifying it.

Reuse existing services and abstractions wherever appropriate.

Do not duplicate existing functionality.

Maintain the existing separation between:

- Core
- Domain
- Application
- Engine
- Rendering
- Workspace
- Infrastructure
- Presentation

The new Platform module must be integrated into this architecture
without leaking operating-system-specific implementation details
into UI, Domain or Application code.

==================================================
PHASE 2 — HOME SCREEN STATES & USER EXPERIENCE
==================================================

The Home Screen must support three distinct initial states.

STATE A — NO SCANNED FOLDERS / EMPTY LIBRARY

If the user has not selected any folders for scanning:

- Do not automatically scan the entire system.
- Do not show an endless loading indicator.
- Do not display a blank or unexplained empty area.

Display a centered, polished empty-state interface.

The main instructional text must communicate:

"Your PDF Library is empty"

"Select a folder to scan for PDF documents, or drag and drop
a PDF file here."

Provide an obvious action:

"Select Folder"

Keep the existing Import PDF and Scan actions available.

The user must be able to:

- Select a folder for scanning.
- Import individual PDF files.
- Drag and drop PDF files directly into the Home Screen.

The empty state must be visually consistent with the existing
OpenPDF Suite design system.

STATE B — SCANNING / LOADING

When the user selects a folder for scanning, transition into
a dedicated loading state.

Display a centered progress indicator.

Display:

"Scanning PDF Library..."

Also display the discovered PDF count whenever available.

Requirements:

- Scanning must run asynchronously.
- Never block the UI thread.
- Update progress without excessive UI refreshes.
- Show useful progress information.
- Keep the interface responsive.
- Handle scanning errors gracefully.
- Do not lose already indexed documents if scanning is interrupted.

When scanning finishes:

Transition automatically to the Library presentation.

If the folder contains no PDF files, show the appropriate
empty Library state.

STATE C — POPULATED PDF LIBRARY

When indexed PDF documents exist:

Display the Library using the selected presentation mode:

- Grid View
- List View

Keep Import PDF and Scan actions accessible.

The Home Screen must transition between these states correctly
without unnecessary application restarts.

==================================================
PHASE 3 — FOLDER MANAGEMENT & PDF SCANNING
==================================================

Implement user-controlled folder indexing.

The user must explicitly select folders that should be scanned.

Do not recursively scan all drives or the entire filesystem
without explicit authorization.

Support:

- Adding folders.
- Removing indexed folders.
- Recursive scanning.
- Manual rescanning.
- Persistent folder registration.
- Multiple registered folders.

Scanning behavior:

1. Enumerate files recursively in registered folders.
2. Identify PDF documents.
3. Ignore unrelated files.
4. Avoid duplicate document entries.
5. Handle inaccessible directories.
6. Handle missing folders.
7. Handle symbolic links and directory loops safely.
8. Handle large directories without blocking the UI.
9. Support cancellation where practical.

Incremental synchronization:

The Library must remain synchronized with registered folders.

Implement filesystem monitoring.

Detect:

- Newly created PDF files.
- Modified PDF files.
- Deleted files.
- Renamed files.
- Moved files where reasonably possible.

Important:

Filesystem watchers are not completely reliable.

Do not depend exclusively on filesystem events.

Implement reconciliation when the application starts
and provide a manual Rescan action.

Handle watcher overflow and lost events.

Debounce repeated filesystem events.

Do not unnecessarily re-index unchanged documents.

Do not regenerate thumbnails when the source PDF has not changed.

When a folder is removed from the indexed-folder list,
define and preserve a clear policy for documents previously
discovered through that folder.

Do not silently delete actual user files.

==================================================
PHASE 4 — PDF IMPORT & DRAG AND DROP
==================================================

Preserve the existing Import PDF action.

It must open a native file selection dialog.

Support importing one or multiple PDF documents.

Imported documents must be added to the persistent Library.

Implement drag-and-drop support on the Home Screen.

Requirements:

- Accept PDF files dragged from Windows Explorer.
- Accept multiple PDF files.
- Validate file types.
- Handle invalid files gracefully.
- Avoid duplicate entries.
- Update the Library immediately.
- Allow a dropped PDF to be opened directly in Reader
  if that behavior is appropriate and consistent with the
  existing application workflow.

Drag-and-drop must work in Empty, Scanning and Populated states
where appropriate.

Provide clear visual feedback while dragging files over the window.

==================================================
PHASE 5 — PERSISTENT PDF LIBRARY & DATABASE
==================================================

SQLite must remain the persistent source of truth
for indexed Library documents.

Inspect the existing database schema before changing it.

Preserve existing user data and implement safe schema migrations.

Store appropriate document information:

- Stable document identity
- Canonical file path
- File name
- File size
- Page count
- PDF title
- PDF author
- PDF subject
- PDF creator
- PDF producer
- Creation date when available
- Modification date when available
- Date added to Library
- Last indexed timestamp
- Last modified filesystem timestamp
- Thumbnail cache reference
- Last reading position
- Pinned state

Not every PDF contains valid metadata.

Handle missing, invalid and malformed metadata safely.

Avoid treating file metadata as guaranteed information.

Prevent duplicate entries for the same document.

Define document identity carefully.

Do not rely only on the filename.

Use canonical paths and appropriate file identity information
where supported by the platform.

THUMBNAIL CACHE:

- Generate thumbnails from the first PDF page.
- Use PDFium through the existing Engine abstraction.
- Generate thumbnails asynchronously.
- Store thumbnail image files in a dedicated cache.
- Store cache references and metadata in SQLite.
- Use appropriate thumbnail dimensions and image quality.
- Support cache invalidation.
- Regenerate thumbnails when the underlying PDF changes.
- Avoid regenerating unchanged thumbnails.
- Handle failed thumbnail generation.
- Never generate all thumbnails synchronously during startup.

Do not store full thumbnail images as SQLite blobs.

==================================================
PHASE 6 — GRID VIEW & LIST VIEW
==================================================

Implement two distinct Library presentation modes.

GRID VIEW:

Display:

- First-page PDF thumbnail as the document cover.
- Document name.
- Page count.
- Useful secondary information.
- Pinned indicator when applicable.

Requirements:

- Consistent card dimensions.
- High-quality thumbnails.
- Appropriate spacing.
- Responsive grid layout.
- Clear hover and selection states.
- Proper context menu support.

Clicking a document opens it in Reader.

LIST VIEW:

Display richer document information:

- File name
- PDF title when available
- Page count
- File size
- Last modified date
- Date added
- File path where appropriate
- Last reading position when available
- Pinned indicator

Support appropriate column sizing and truncation.

Clicking a document opens it in Reader.

VIEW PREFERENCES:

Persist the selected view mode.

After application restart, restore the previous view mode.

Do not unnecessarily rebuild the Library when switching views.

==================================================
PHASE 7 — SORTING & PIN TO TOP
==================================================

Implement professional sorting controls.

Sorting criteria:

- Name
- Date Added
- Date Modified
- File Size
- Page Count

Support:

- Ascending
- Descending

Persist sorting preferences.

PIN MANAGEMENT:

Add context menu actions:

- Pin to Top
- Unpin

Behavior:

1. Unpinned documents display "Pin to Top".
2. Pinned documents display "Unpin".
3. Pinning must be persisted in SQLite.
4. Multiple documents can be pinned.
5. Pinned documents must always appear above unpinned documents.
6. This behavior must apply to both Grid View and List View.
7. Pinned documents must preserve the active sorting order
   relative to other pinned documents.
8. Unpinned documents must preserve the active sorting order.
9. Unpinning restores the document to its normal sorted position.
10. Pinning and unpinning must update the Library immediately.
11. No rescan must be required.
12. Pin state must survive application restarts.

Pinning must not be implemented as UI-only state.

Use the existing LibraryEntry model and SQLite repository
where appropriate.

Add a subtle pin icon to pinned documents.

Do not use large or visually distracting badges.

SORT ORDER:

Pinned documents must be sorted as a separate priority group.

The effective ordering must be:

1. Pinned documents, sorted by the active sorting criteria.
2. Unpinned documents, sorted by the active sorting criteria.

Changing the sorting criteria must not remove pinned priority.

==================================================
PHASE 8 — DOCUMENT CONTEXT MENU
==================================================

Implement a professional context menu for Library items.

Required actions:

- Open PDF
- Info
- Pin to Top / Unpin
- Remove from Library
- Delete

OPEN PDF:

Open the selected document in Reader.

INFO:

Open a dedicated document information dialog.

Display all available information:

- File name
- Full file path
- File size
- Page count
- PDF title
- Author
- Subject
- Creator
- Producer
- Creation date
- Modification date
- Date added
- Last indexed timestamp
- Reading position
- Availability status

Display only available metadata.

Do not fabricate missing values.

REMOVE FROM LIBRARY:

Remove the Library database entry and associated application
references without deleting the actual PDF file.

DELETE:

Move the actual PDF file to the operating system Recycle Bin
when supported.

Require explicit confirmation.

If the file cannot be deleted, report the error and preserve
the Library state appropriately.

Never silently perform permanent deletion.

All context menu actions must be accessible through keyboard
interaction where appropriate.

==================================================
PHASE 9 — PLATFORM MODULE
==================================================

Create a dedicated Platform module.

This module isolates operating-system-specific functionality.

The rest of the application must depend on platform-neutral
interfaces rather than platform-specific APIs.

Do not scatter operating-system checks throughout the codebase.

Do not write patterns such as:

if (win32) ...
else if (unix) ...
else if (apple) ...

Use separate platform implementations selected through
the existing CMake configuration.

Create appropriate interfaces for:

- File association registration
- External document-open requests
- Filesystem monitoring
- Recycle Bin operations
- Native file dialogs where appropriate

The Application and Workspace layers must not depend directly
on Windows APIs.

WINDOWS X64 IMPLEMENTATION:

Implement Windows integration first.

Support:

1. Register OpenPDF Suite as an available PDF application.
2. Integrate with Windows "Open With".
3. Register correct application metadata.
4. Support PDF file association.
5. Receive file paths from command-line arguments.
6. Handle paths containing spaces.
7. Handle Unicode and non-ASCII paths.
8. Handle multiple PDF file arguments.
9. Forward requests to an existing application instance.
10. Open requested documents directly in Reader.
11. Handle invalid or inaccessible files safely.
12. Avoid unnecessarily changing the user's default PDF application.

Use the appropriate Windows registration mechanisms.

Do not require administrator privileges unless genuinely necessary.

Do not claim macOS or Linux support without actual implementations.

==================================================
PHASE 10 — SINGLE INSTANCE & OPEN REQUEST ROUTING
==================================================

Implement reliable document-open request routing.

When a user opens a PDF through Windows Explorer or
"Open With":

- If OpenPDF Suite is not running, start it and open the document.
- If OpenPDF Suite is already running, forward the request
  to the existing instance.
- Do not create unnecessary application instances.
- Support multiple requested PDF files.
- Preserve correct Unicode paths.
- Handle duplicate open requests safely.

Use a reliable inter-process communication mechanism.

Keep this functionality independent of UI implementation.

==================================================
PHASE 11 — SETTINGS & PREFERENCES
==================================================

Persist appropriate Library preferences:

- Grid/List mode
- Sorting criteria
- Sorting direction
- Registered folders
- Relevant Library display preferences

Preserve existing application settings.

Do not reset user preferences during database migration.

==================================================
PHASE 12 — TESTING
==================================================

Create realistic test fixtures.

Test:

FOLDER SCANNING:
- Initial scan.
- Multiple folders.
- Recursive scanning.
- Newly created PDF files.
- Modified PDF files.
- Deleted PDF files.
- Renamed files.
- Missing folders.
- Permission errors.
- Corrupted PDFs.
- Large PDF collections.
- Cancellation.
- Watcher overflow and reconciliation.

DATABASE:
- Persistence after restart.
- Schema migrations.
- Duplicate prevention.
- Document identity.
- Metadata updates.
- Thumbnail references.
- Pin persistence.

THUMBNAILS:
- Initial generation.
- Cache reuse.
- Cache invalidation.
- Corrupted document handling.
- Missing cache files.

PRESENTATION:
- Grid View.
- List View.
- View persistence.
- Sorting.
- Sorting direction.
- Pinned priority.
- Multiple pinned documents.
- Pin/unpin persistence.

CONTEXT MENU:
- Open PDF.
- Info.
- Pin to Top.
- Unpin.
- Remove from Library.
- Delete and Recycle Bin behavior.

PLATFORM:
- File association registration.
- Open With integration.
- Command-line arguments.
- Unicode paths.
- Paths containing spaces.
- Multiple file arguments.
- Existing-instance request forwarding.
- Invalid file handling.

DRAG AND DROP:
- One PDF.
- Multiple PDFs.
- Invalid files.
- Duplicate files.
- Dragging over different Home Screen states.

Ensure all background jobs are cancellable where appropriate.

Ensure safe shutdown while scanning or generating thumbnails.

==================================================
PHASE 13 — BUILD, RUN & VISUAL VALIDATION
==================================================

This phase is mandatory.

Perform the following:

1. Configure Debug.
2. Build Debug.
3. Run all Debug tests.
4. Configure Release.
5. Build Release.
6. Run applicable Release tests.
7. Launch the actual application.
8. Inspect the actual GUI.

VISUAL TESTING:

Inspect and capture screenshots of:

- Empty Library state.
- Folder selection workflow.
- Scanning state.
- Populated Grid View.
- Populated List View.
- Sorting controls.
- Pinned documents.
- Document context menu.
- Document information dialog.
- Drag-and-drop interaction.
- Reader navigation after opening a document.

Verify:

- Layout consistency.
- Typography.
- Spacing.
- Light theme.
- Dark theme.
- Icons.
- Tooltips.
- Hover states.
- Loading indicators.
- Error states.
- Window resizing.
- UI responsiveness.

FUNCTIONAL TESTING:

Perform actual filesystem operations.

Create, modify, rename and delete test PDF files.

Verify that the Library updates correctly.

Restart the application and verify persistence.

Test Windows "Open With" integration using actual PDF files.

If any issue is discovered:

- Investigate its root cause.
- Fix the implementation.
- Rebuild.
- Rerun relevant tests.
- Relaunch the application.
- Repeat visual inspection.

Do not consider compilation alone sufficient.

Do not claim visual validation if the application
was not actually launched and inspected.

If a test cannot be performed because the environment
lacks the necessary capability, report that limitation honestly.

==================================================
PHASE 14 — DOCUMENTATION
==================================================

Create:

docs/progress/progress_007.md

Document:

- Architectural changes.
- New modules.
- New interfaces.
- Database schema changes.
- Migration strategy.
- Folder scanning design.
- Filesystem synchronization.
- Thumbnail caching.
- Grid/List implementation.
- Sorting and pinning behavior.
- Context menu behavior.
- Platform module architecture.
- Windows integration.
- Single-instance request routing.
- Tests performed.
- Debug build results.
- Release build results.
- Visual inspection results.
- Known limitations.
- Remaining issues.

Include:

- Baseline Git commit hash.
- Final Git commit hash.

Update architecture documentation when necessary.

==================================================
FINAL ACCEPTANCE CRITERIA
==================================================

The milestone is complete only when:

1. The empty state works correctly when no folders are registered.
2. Folder selection starts asynchronous scanning.
3. Scanning displays a proper loading indicator and progress.
4. Registered folders are persisted.
5. Incremental synchronization works.
6. Import PDF remains functional.
7. Drag and drop works.
8. Grid View works.
9. List View works.
10. Sorting works and persists.
11. Pin to Top works and persists.
12. Pinned documents always appear above unpinned documents.
13. Context menu actions work.
14. Document information is accurate.
15. Remove from Library preserves the actual PDF file.
16. Delete uses the Recycle Bin when supported.
17. Thumbnails are generated and cached correctly.
18. Windows Open With integration works.
19. Existing application instance routing works.
20. Existing Reader functionality remains intact.
21. Debug and Release builds succeed.
22. Automated tests pass.
23. Actual GUI inspection is completed.
24. Documentation is updated.
25. Git checkpoints are available for rollback.

Do not mark the milestone complete prematurely.

If an implementation fails, fix and retest it.

If the redesign cannot be made reliable, restore the baseline
commit instead of leaving the repository in a broken state.

==================================================
FINAL ENGINEERING REPORT
==================================================

At completion, report:

- What was implemented.
- What was tested.
- What was visually verified.
- What remains unverified.
- Debug build result.
- Release build result.
- Test results.
- Windows integration results.
- Baseline commit hash.
- Final commit hash.
- Known limitations.

Be precise and honest.

Do not report planned functionality as implemented functionality.