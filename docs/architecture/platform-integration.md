# Platform Integration

## 1. Goal

The platform module isolates host operating-system integration from application workflows. Callers should depend on platform-neutral interfaces and should not include Windows headers or manipulate the registry directly.

The module is part of the current CMake build as `openpdf_platform`.

## 2. Service composition

`PlatformServices::createDefault()` creates the configured implementations for:

- File association registration.
- Recycle Bin operations.
- Native PDF and folder dialogs.

The composition root passes this service bundle to the main window. The platform backend selection is implemented inside the platform module.

The current tree includes a Windows backend and a stub backend. The presence of a stub does not mean all native integrations are implemented for Linux or macOS.

## 3. Public contracts

### Native file dialog

`INativeFileDialog` provides:

- `selectPdfFiles(QWidget*)` for selecting PDF files.
- `selectFolder(QWidget*, title)` for selecting a folder.

The interface uses Qt types because it is a UI-facing platform service. It should not be pulled into the domain layer.

### File association

`IFileAssociation` reports support/registration state and can register the application for the current user using an executable path.

On Windows, registration writes per-user registry entries so OpenPDF Suite appears in "Open With". The implementation is designed not to replace the user's default PDF handler and does not require machine-wide administrator rights.

Registration success must be checked and surfaced; a persisted "attempted" setting is not proof that registration succeeded.

### Recycle Bin

`IRecycleBin` exposes a move-to-Recycle-Bin operation. The Windows implementation uses the shell file operation with undo semantics. It returns an error if the operation fails.

Do not substitute permanent deletion when the platform does not support a Recycle Bin operation. Unsupported platforms should report the capability as unavailable.

### Filesystem watcher

The `FileSystemWatcher` abstraction reports changed paths and root/watch errors. The Qt implementation:

- Watches registered directory trees.
- Debounces repeated events for 700 ms.
- Adds newly observed child directories when possible.
- Has a current maximum of 4,000 watched directories.
- Emits overflow/unavailable signals when a root cannot be watched or the watch limit is reached.

Filesystem watchers are advisory. Events can be lost, and watch limits vary by operating system. Reconcile with a scan after startup, on demand, and after watcher overflow rather than treating events as a complete journal.

### Command-line paths

The platform module parses PDF paths from command-line arguments. Keep path handling Unicode-safe and avoid assuming paths contain no spaces.

### Single-instance routing

`SingleInstance` uses `QLocalServer` and `QLocalSocket`:

1. The first process attempts to listen on an application-specific local server name.
2. A later process probes the endpoint.
3. If a primary instance is reachable, the secondary process sends its PDF paths and exits.
4. The primary emits `openRequested(QStringList)` for the UI to handle.

The current wire payload includes a protocol magic value (`OPDF`) and protocol version (1), followed by a QStringList serialized with Qt 6.0 QDataStream format. UTF-16 QString transport preserves Unicode paths and spaces.

A failed live probe permits removal of a stale local-server endpoint before retrying the listen operation.

## 4. Security and reliability considerations

- Use per-user registration rather than machine-wide registry modification.
- Quote executable and file placeholders in shell commands.
- Validate incoming file paths before opening.
- Keep the single-instance endpoint scoped to the current user where supported.
- Reject unknown protocol magic/version values.
- Do not trust filesystem watcher events as complete.
- Never silently replace Recycle Bin behavior with permanent deletion.
- Do not store sensitive document contents in platform settings.

## 5. Cross-platform expansion

Before adding Linux or macOS implementations, define the capability and user-visible behavior for each service. Keep platform-specific code in dedicated backend files and test both supported and unsupported paths.

Cross-platform build presets alone do not prove that shell integration, file associations, or recycle behavior are implemented on every operating system.
