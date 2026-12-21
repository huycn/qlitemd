# qt_md_liteviewer: plan

Status: Phases 1-8 done. Open: first CI run and Windows build, the release decision, file associations, zh_CN translation. Update the **Progress** section at the end of every session.

## Goal

A small but complete Markdown viewer that runs on Linux and Windows:

- folder `apps/qt_md_liteviewer/`, CMake target `qt_md_liteviewer`, executable `qtmdview`
- uses only `qlitemd::markdown_view` and Qt Widgets: no FluentUI, no QWindowKit
- a first-class target next to `qt_md_viewer`: built by default at top level, tested in
  CI on Linux and Windows, installable

`examples/qt_widget_minimal` stays as it is (the `add_subdirectory` smoke example).

### In scope

Open a file (CLI, dialog, drag-and-drop, recent files); live reload; follow the system
light/dark theme with a manual override; zoom; find; heading outline; link handling;
print and export to HTML; remembered window and preferences.

### Out of scope (for now)

Tabs, a file tree, editing, a full-text search across files, custom chrome or a
frameless window, an installer of its own. `qt_md_viewer` already covers those.

## What the widget already gives us

`src/markdown_view/markdown_view.h`. Most features are wiring, not new logic:

| Need | API |
|---|---|
| Load / show | `LoadFile`, `SetContent`, `ShowPlaceholder`, `loadFailed`, `renderFinished` |
| Live reload | Built-in file watcher; emits `documentReloaded` |
| Theme | `SetTheme(MarkdownTheme::Light/Dark)`: CSS, formula and Mermaid colors |
| Zoom | `ZoomIn`, `ZoomOut`, `ResetZoom`, `SetZoomFactor`, `zoomChanged` |
| Find | `FindText(text, flags, &wrapped, incremental, &index, &count)`, `ClearSelection` |
| Outline | `outline()` -> `MarkdownHeading{level, text, anchor}`, `outlineChanged`, `ScrollToAnchor` |
| Links | `linkClicked(QUrl)`, `imageClicked(QUrl)` |
| Output | `Print(QPrinter*)`, `ExportHtml(path, &error)` |
| Position | `ScrollPosition`, `SetScrollPosition` |

## Rules for this app

From CLAUDE.md, plus the session agreements:

- Comments in **English**.
- Google C++ style, no namespaces, `#define` guards.
- QWidget subclasses split `initUi()` / `initSignals()`.
- UI strings use `tr()`, with English as the source language. A zh_CN translation is
  optional and comes last.
- Every new widget gets an `objectName`.
- No hard-coded styles; theme colors come from the widget's CSS.
- Icons are SVG in the app's own qrc. No emoji, no `QStyle` standard icons.
- Keep logic that can be tested apart from widgets, and give it headless GoogleTest tests
  under `tests/qt_md_liteviewer/`, labeled `MARKDOWN`.
- It must build with Qt 5.12–5.15 and Qt 6. Guard Qt 6.5+ APIs with `QT_VERSION_CHECK`.

## Layout

```text
apps/qt_md_liteviewer/
  CMakeLists.txt
  main.cpp                 app setup, CLI options (files, --theme, --new-instance,
                           --smoke, --screenshot), single-instance hand-off
  liteviewer_app.{h,cpp}     owns all windows; OpenPaths(), NewWindow(), shared settings
  liteviewer_window.{h,cpp}  QMainWindow: menus, central MarkdownView, docks (one document)
  single_instance.{h,cpp}  QLocalServer/QLocalSocket hand-off and message format
  theme_follower.{h,cpp}   system color scheme -> MarkdownTheme (+ change signal)
  recent_files.{h,cpp}     MRU list logic (pure, testable)
  liteviewer_settings.{h,cpp} QSettings load/save (geometry, theme mode, zoom, recents)
  find_bar.{h,cpp}         Ctrl+F bar under the view
  outline_dock.{h,cpp}     heading tree dock
  liteviewer.qrc + icons/    app icon and menu/toolbar SVGs
tests/qt_md_liteviewer/
  CMakeLists.txt, *_test.cpp
```

The top-level `CMakeLists.txt` gets `option(QLITEMD_BUILD_QT_MD_LITEVIEWER ...)`. It defaults
to `QLITEMD_IS_TOP_LEVEL` on every platform and is forced off by `QLITEMD_CORE_ONLY` or
when `QLITEMD_BUILD_QT_WIDGET=OFF`.

## Phases

Each phase should fit in one session and leave the build green. Finish a phase with:
- a build on Linux Qt 6,
- `ctest -L MARKDOWN`,
- a manual run of `qtmdview`,
- a line in **Progress**.

### Phase 1: Skeleton and build wiring
- [x] Add the `QLITEMD_BUILD_QT_MD_LITEVIEWER` option and `add_subdirectory` in the
      top-level CMake.
- [x] Add `apps/qt_md_liteviewer/CMakeLists.txt` with `OUTPUT_NAME qtmdview`, output to
      `${PROJECT_BINARY_DIR}/bin`, MSVC `/utf-8 /W4`, and a dependency on
      `qlitemd_runtime_dlls`. Use `observatory`'s CMake as the template.
- [x] Add `main.cpp`, `LiteViewerApp` and `LiteViewerWindow` (a QMainWindow holding a
      central `MarkdownView`). `LiteViewerApp` owns the windows from the start, even before
      single instance exists, so Phase 3 only adds the hand-off. Each positional file
      argument opens a window; with none, show one window with a welcome placeholder.
- [x] Add `--smoke` and `--screenshot <png>`, with the same behavior as
      `qt_widget_minimal`, for CI.
- [x] The window title shows the file name.
- [x] Add a `tests/qt_md_liteviewer/` scaffold with one trivial test, so the wiring exists.
- Done when `qtmdview README.md` renders on Linux Qt 6, `qtmdview --smoke README.md` exits 0
  under `QT_QPA_PLATFORM=offscreen`, and Qt 5 configure and build still work.

### Phase 2: Opening files
- [x] File menu with Open (Ctrl+O), Reload (F5), Recent Files and Quit.
- [x] Drag and drop `.md`/`.markdown`/`.txt` onto the window.
- [x] `RecentFiles`: pure MRU logic (dedupe, cap at 10, drop missing files on load), with
      unit tests.
- [x] Show `loadFailed` in the status bar or a message box. A failed load must not lose
      the previous document.
- [x] Links:
  - `#anchor` calls `ScrollToAnchor`.
  - Relative `.md` links open in the same window.
  - `http(s)`/`mailto` go through `QDesktopServices::openUrl`.
  - Everything else is ignored, with a status-bar note.
- [x] Back/forward history (Alt+Left/Right) for in-app link navigation (moved to
      Phase 7 and done there).
- [x] Verify the built-in live reload: edit the file and the view updates, keeping its
      scroll position.

### Phase 3: Single instance and multiple windows
- [x] Measure first: compare 3 separate processes against 1 process with 3 windows
      (peak and steady memory for the same 3 documents). Record the numbers in
      **Progress**. This is the baseline for the expected saving.
- [x] `SingleInstance`:
  - The server name is per user (for example `qtmdview-<user name hash>`).
  - The client connects; on success it sends a message with its working directory, the
    absolute file paths and the activation token, waits for an acknowledgement, and the
    process exits 0.
  - If the connection fails, the process becomes the server. A stale socket left by a
    crash is cleared with `QLocalServer::removeServer()` before `listen()`. If `listen()`
    loses a race, it retries the client path once.
- [x] Message format: versioned, length-prefixed UTF-8 JSON
      (`{"v":1,"cwd":...,"files":[...],"token":...}`). Keep parsing and encoding as pure
      functions.
- [x] `LiteViewerApp::OpenPaths()` opens one window per path. New windows are cascaded from
      the active one, raised and activated.
- [x] Window activation:
  - Wayland: forward `XDG_ACTIVATION_TOKEN` from the client environment and apply it
    (Qt 6 xdg-activation) before `requestActivate()`. Otherwise the window may open
    behind others; that is acceptable as a fallback.
  - X11 and Windows: `raise()` and `activateWindow()`.
- [x] File > New Window (Ctrl+N); Close Window (Ctrl+W); Quit (Ctrl+Q) closes all.
- [x] `--new-instance` flag; `--smoke` and `--screenshot` imply it, so CI never talks to
      a user's running instance.
- [x] Link `Qt::Network` (`QLocalServer` lives there) in the app's CMake.
- [x] Tests:
  - Message encode/decode round-trip, including rejecting bad or short messages.
  - Server/client hand-off in one test process with a unique server name.
- Done when, with a running `qtmdview`, `qtmdview a.md b.md` opens two new windows in the
  same process (check with `pgrep qtmdview`), and a crash followed by a relaunch still
  works.

### Phase 4: Themes
- [x] `ThemeFollower`:
  - On Qt 6.5 and later, `QStyleHints::colorScheme()` and `colorSchemeChanged`.
  - Otherwise, palette lightness (`Window` < 128) and `ApplicationPaletteChange`.
  - It emits `systemDarkChanged(bool)`; the app resolves the mode to a
    `MarkdownTheme`.
  - Linux (added during the phase): the xdg-desktop-portal color-scheme comes
    first, because Qt's KDE theme can disagree with it.
- [x] View > Theme: Auto / Light / Dark (a radio group). `--theme light|dark|auto`
      overrides it for one run.
- [x] Unit test for the mode/scheme -> `MarkdownTheme` mapping. Keep it a pure function
      so no platform is needed.
- [ ] (User) Manual check: switch the desktop to dark (KDE / GNOME through the portal) and
      confirm that the window and the content follow it live.
- Note: on GNOME/Hyprland, Qt only sees dark mode through xdg-desktop-portal or the gtk3
  platform theme. Document this in the README.

### Phase 5: Reading tools
- [x] Zoom: Ctrl+= / Ctrl+- / Ctrl+0 and Ctrl+wheel. The current zoom shows in the
      status bar.
- [x] `FindBar`:
  - Ctrl+F opens it and Esc closes it.
  - Searches as you type (incremental).
  - Enter/F3 goes to the next match, Shift+F3 to the previous one.
  - Shows "3 of 12" and a wrap notice.
  - Has a case-sensitive toggle.
- [x] `OutlineDock`: a heading tree built from `outline()`, refreshed on `outlineChanged`.
      Clicking a heading calls `ScrollToAnchor`. Toggle it with Ctrl+Shift+O.
- [x] Tests:
  - Outline -> tree building (level nesting) as pure logic.
  - The find-bar state, using QtTest offscreen.

### Phase 6: Settings and output
- [x] `LiteViewerSettings` in QSettings: window geometry and state, theme mode, zoom,
      outline visibility and recent files.
- [x] Settings are shared by all windows in the instance. Window geometry is saved from
      the last window that moved or resized; new windows cascade from it.
- [x] When the main instance starts with no file argument, reopen the last file (on by
      default) and restore its scroll position after `renderFinished`.
- [x] Print (Ctrl+P), which needs `Qt::PrintSupport`, and Export HTML (Ctrl+Shift+E).
- [x] View menu toggles that call existing widget setters: code line numbers, formula
      on/off, Mermaid on/off, GitHub vs MPE admonitions.
- [x] Tests: round-trip settings through a temp INI file.

### Phase 7: Polish
- [x] Back/forward history (Alt+Left/Right) for in-app link navigation (moved from
      Phase 2).
- [x] App icon (SVG in qrc, plus a Windows `.rc` icon) and an About dialog with version
      and licenses.
- [x] Toolbar (optional): Open, Back/Forward, Zoom, Find, Outline. Icons switch with the
      theme.
- [x] Check keyboard focus and tab order. Give every widget an `objectName`.
- [ ] (Optional) zh_CN translation through the same lrelease pattern as observatory.

### Phase 8: Integration and docs
- [x] Install rules: the `Runtime` component installs `qtmdview`; on Windows, run
      `windeployqt` as `qt_md_viewer` does.
- [x] CI (`.github/workflows/build.yml`):
  - Linux job builds liteviewer and runs `qtmdview --smoke` offscreen.
  - Windows jobs do the same.
- [x] Docs:
  - README and README.zh-CN: a new "Apps" entry, build/run instructions and the Linux
    theme note.
  - CLAUDE.md: code structure and the option.
  - CHANGELOG entry.
- [ ] Ship `qtmdview`. Decided: its own GitHub release, not the `qt_md_viewer`
      installer. `.github/workflows/qtmdview-release.yml` (tag `qtmdview-vX.Y.Z`, or
      by hand for artifacts only) builds a portable Windows x64 zip and a Linux
      x86_64 AppImage, Release with no debug info. Check this off after the
      first run succeeds; the AppImage step (linuxdeploy) has not run yet.

## Decisions

- Window model: **single instance, one window per launched file**.
  - The first `qtmdview` becomes the main instance and owns every window. All windows share
    one process, so the render service, the QuickJS runtimes and the caches are loaded
    once.
  - Launching `qtmdview <files>` again hands the paths to the main instance, which opens
    one new window per file, and the second process exits.
  - `qtmdview` with no file opens one empty window.
  - Opening a file from inside a window (File > Open, Recent Files, drag-and-drop, a
    relative `.md` link) replaces that window's document.
  - File > New Window (Ctrl+N) opens an empty window in the same process.
  - `--new-instance` skips the hand-off and runs a separate process, for debugging or
    isolation.
  - The process exits when its last window closes.
- `.md` file associations (a Linux `.desktop` MIME entry, the Windows registry or
  installer) come after Phase 8, as a separate step.

## Progress

Add one line per session: date, phase, what was done, anything left half-done.

- 2026-11-29: plan written. Name agreed: `qt_md_liteviewer` / `qtmdview`. No code yet.
- 2026-11-29: decided the window model (one window per launch; in-app opens reuse the
  window). File associations come later.
- 2026-11-29: replaced that with a single instance with one window per launched file (new
  Phase 3); later phases renumbered 4-8.
- 2026-11-29: Phase 1 done.
  - Added the `QLITEMD_BUILD_QT_MD_LITEVIEWER` option (on at top level; off with
    CORE_ONLY or no widget), `apps/qt_md_liteviewer` (`main.cpp`, `LiteViewerApp`,
    `LiteViewerWindow`) and `tests/qt_md_liteviewer` (5 tests).
  - Linux Qt 6: `ctest -L MARKDOWN` 55/55 passed; `qtmdview --smoke` and `--screenshot`
    work.
  - Linux Qt 5: builds; the test and smoke run pass.
  - There is no run script, because `configure_run_script` launches `./<target>` and
    cds into bin/, which breaks relative file arguments. Revisit in Phase 8 for
    Windows.
  - Not done: an interactive windowed run (the user checks), and a Windows build.
- 2026-11-29: renamed liteview -> liteviewer everywhere (folders, files, classes, CMake option
  `QLITEMD_BUILD_QT_MD_LITEVIEWER`, objectNames). The executable stays `qtmdview`.
- 2026-11-29: Phase 2 done.
  - Added the File menu: Open (Ctrl+O, multi-select), Open Recent (with Clear), Reload
    (F5, keeps the scroll position) and Quit (Ctrl+Q).
  - Drag and drop: the first file replaces the current document; the others open in
    new windows.
  - New modules:
    - `RecentFiles`: up to 10 files, saved in QSettings `recent_files`; missing files
      are dropped on load.
    - `ClassifyLink`: `#anchor` scrolls, `.md` links open in place, http(s)/mailto open
      in the desktop browser, and anything else (including local non-Markdown files)
      only gets a status-bar note.
    - `document_files`: file-type, readability and path helpers.
  - Opening a missing or unreadable file keeps the current document: the app checks
    first, because `MarkdownView::LoadFile` clears the document when it fails.
  - The widget's `loadFailed` reasons are hard-coded Chinese, so the app shows its own
    English messages.
  - `--smoke` and `--screenshot` now use a standalone window, so they never write the
    user's settings.
  - Tests: `test_liteviewer_logic` (21) and `test_liteviewer_app` (16). They use temporary
    QSettings and test-mode paths.
  - Results: Linux Qt 6 `ctest -L MARKDOWN` 56/56, `test_liteviewer_app` passed 5 times
    in a row; Linux Qt 5 builds and both tests pass.
  - Gotcha: Qt delivers a Drop only to the widget that accepted the DragEnter, so tests
    send DragEnter first. Its QPoint constructor is deprecated in new Qt 6, so the
    warning is silenced locally.
  - Back/forward history moved to Phase 7.
  - Not done: a manual GUI check of the menus, the file dialog and a real drag from a
    file manager.
  - Known library issue (not fixed here): if a watchdog reload fails inside
    `MarkdownView::OnReloadTick`, the widget shows its own Chinese message in the view.
- 2026-11-29: Phase 3 done.
  - Memory baseline: README.md, `examples/avalonia_mdhtml/sample.md` and
    `docs/plan/resvg-merman-backends.md`, measured 10 s after launch, offscreen.
    - 3 separate processes: RSS 288 MB, PSS 154 MB.
    - 1 process with 3 windows: RSS 175 MB, PSS 121 MB.
    - Saving: about 33 MB PSS (21%), or 113 MB RSS. Peak equalled steady at 10 s.
  - New modules:
    - `handoff_message`: pure encode/decode of the length-prefixed JSON frame
      (1 MB cap, one frame per connection, trailing bytes rejected), path resolution
      against the sender's cwd, and the per-user server name (`qtmdview-` + 16 hex
      chars of SHA-256 of the home directory).
    - `single_instance`: `Start()` returns Primary, Forwarded or Standalone.
      - It tries to forward first. If that fails, it takes a `QLockFile` next to the
        socket, then calls `removeServer` and `listen` with `UserAccessOption`.
      - The lock replaces the "retry once after a lost listen race" idea: two
        racing launches can no longer both remove the socket and listen.
      - `setStaleLockTime(0)`, so a long-running primary never looks stale by age;
        a crashed owner is still detected through its PID.
      - If the lock is held but nobody answers, it retries for 3 s, then runs
        standalone.
      - The server acknowledges with one byte before opening windows, and drops a
        peer that is malformed or silent for 5 s.
    - `window_placement`: pure `CascadePosition` (32 px step, starts over at the
      screen's top-left when the window would leave the available area).
  - `LiteViewerApp::OpenHandoff`: one window per file, each cascaded from the one
    before (activation is asynchronous, so the active window is not a reliable
    reference). The last window is raised and activated.
  - Wayland activation: the client reads `XDG_ACTIVATION_TOKEN` before
    `QApplication` exists; the primary puts it back into that variable right
    before `activateWindow()`, only on the wayland platform. Qt 6's xdg-shell plugin
    reads the variable when a window requests activation (checked in the
    6.12 plugin). Qt 5 on Wayland has no xdg-activation, so windows may open
    behind others there.
  - File menu: New Window (Ctrl+N) and Close Window (Ctrl+W). Quit still closes all.
  - `--new-instance` added. `--smoke` and `--screenshot` never touch the instance:
    they return before `SingleInstance` is created.
  - CMake: `Network` is added to the Qt components when the liteviewer option is on;
    the app links `Qt::Network`.
  - Tests:
    - `test_liteviewer_logic`: 34 tests (hand-off message and placement added).
    - New `test_liteviewer_instance`: 6 tests, with a real `QLocalServer` under a
      unique name, and the client running on a thread.
    - `test_liteviewer_app`: 20 tests (hand-off, New Window, Close Window).
  - Results:
    - Linux Qt 6: `ctest -L MARKDOWN` 57/57; instance and app tests passed 10 runs
      in a row.
    - Linux Qt 5: builds, and the 3 liteviewer tests pass.
  - End-to-end (offscreen, isolated HOME): a running `qtmdview a.md`, then
    `qtmdview b.md c.md` forwards and exits 0 in about 20 ms, with one process
    left. After `kill -9`, the stale socket and lock remain, and the next launch
    takes over. `--new-instance` gives a second process.
  - Gotcha: Qt 5 cannot assign a brace list to `QStringList` (ambiguous
    `operator=`); wrap it in `QStringList({...})`.
  - The socket and lock live in `QDir::tempPath()`, so launches with a different
    `TMPDIR` get separate instances.
  - Not done: a manual check on the real desktop (Wayland activation, cascading on
    X11 or Windows) and a Windows build.
- 2026-11-29: Phase 3 security hardening (the socket used to sit in the shared `/tmp`
  with a predictable name).
  - Threats:
    - Another local user plants a socket at that name: our client would send it the
      cwd, file paths and activation token, and exit 0 on its fake ack.
    - Another user plants the `.lock`: single instance is gone, plus a 3 s wait on
      every launch.
    - On Windows the pipe namespace is machine-wide, and a pipe server may
      impersonate its clients.
  - New `instance_security` module:
    - `InstanceEndpoint {server_name, lock_path}`.
    - Unix: both files live in `$XDG_RUNTIME_DIR` when it is private. Otherwise they
      go in `<temp>/qtmdview-<uid>`, created 0700. The directory is checked with
      `lstat` (no symlinks, owned by us, no group or other bits); if the check
      fails, qtmdview runs alone. The socket path is capped at 100 bytes.
    - Windows: the pipe name carries the session ID (`-s<id>`), and the lock lives
      in the per-user `%TEMP%`.
    - `PeerIsCurrentUser`:
      - Linux: `SO_PEERCRED`; other Unix: `getpeereid`.
      - Windows: `GetNamedPipe{Server,Client}ProcessId`, then the process token's
        user SID compared with `EqualSid`.
      - Any error counts as a different user (fail closed).
      - The client checks before sending anything, and the server checks before
        reading.
    - Windows `ConnectToInstance` opens the pipe itself with `CreateFileW` at
      `SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION` (overlapped), then hands
      it to `QLocalSocket::setSocketDescriptor`.
  - The Win32 code is in the Qt-free `win_pipe_security.{h,cpp}` (Windows-only
    sources; links `advapi32`).
  - Tests:
    - `test_liteviewer_instance` is now 16 tests: private-directory rules, the
      XDG and temp fallback, a squatted 0777 fallback, the path-length cap, a
      same-user peer pair, an unconnected socket, and endpoints per test in a
      `QTemporaryDir`.
  - Verified:
    - Linux Qt 6: `ctest -L MARKDOWN` 57/57; the instance test passed 10 runs.
    - Linux Qt 5: the liteviewer tests pass.
    - An impostor socket served from a rootless Podman container as another host
      UID: our client logged "owned by another user", the impostor received 0
      bytes, and the launch became primary. The same server running as us got the
      82-byte message.
    - `win_pipe_security.cpp` compiles with MinGW (`-Wall -Wextra -Wpedantic`) in
      an Arch container.
    - End-to-end: the socket and lock live in `/run/user/1000`; with
      `XDG_RUNTIME_DIR` unset, in `$TMPDIR/qtmdview-1000` (0700); with that
      directory squatted at 0777, qtmdview runs alone.
  - Gotcha: Unix socket paths cap at about 104-108 bytes, and a deep `TMPDIR` (like
    the Claude scratchpad) exceeds it. qtmdview then runs alone and says so.
  - Not done: a real Windows build and run (the Qt side of `ConnectToInstance`, the
    pipe DACL and the peer check against a second account).
- 2026-11-29: Phase 4 done.
  - Finding on this machine (KDE Plasma, Wayland, Qt 6.12):
    - Qt's KDE platform theme reports Light, because `kdeglobals` sets no color
      scheme, so it falls back to Breeze Light.
    - The xdg-desktop-portal says "prefer dark" (`color-scheme` = 1).
    - That is why the viewer did not follow the dark theme.
  - `ThemeFollower` (sources, first known wins):
    1. Linux: the portal through the new `PortalColorScheme`, a Qt DBus `ReadOne`,
       falling back to `Read`, with a 500 ms timeout, plus the `SettingChanged`
       signal.
    2. Qt 6.5+: `QStyleHints::colorScheme` and `colorSchemeChanged`.
    3. Palette lightness (`Window` < 128) through `ApplicationPaletteChange` on
       qApp.
    - The rules are pure functions: `PortalColorPreference` and
      `CombineSystemDark`.
  - Modes: `ThemeMode` Auto/Light/Dark, with `ParseThemeMode`, `ThemeModeName` and
    `ResolveTheme`.
    - View > Theme is a radio group; the mode is app-wide, and a change in one
      window updates every window's check mark and theme.
    - It is saved in QSettings `theme_mode` (an unknown value means Auto). Phase 6
      folds this into `LiteViewerSettings`.
    - `--theme auto|light|dark` lasts one run and is not saved. It is ignored when
      the files are handed to a running qtmdview, and it also applies to `--smoke`
      and `--screenshot`. A bad value exits 64.
  - Forced Light or Dark calls `QStyleHints::setColorScheme` on Qt 6.8+, so the
    window chrome can follow where the platform supports it. The app resets it to
    Unknown on exit or when returning to Auto. The KDE theme ignores it (probed),
    so on this machine the frame and menus stay light; that is a KDE color-scheme
    setting, not something the app paints.
  - Gotcha: `MarkdownView::SetTheme` re-renders documents but not the placeholder
    page, so the window remembers its placeholder text and re-shows it after a
    theme change.
  - CMake: the `DBus` component and `QLITEMD_LITEVIEWER_PORTAL` on UNIX and not
    APPLE; `portal_color_scheme.{h,cpp}` is a Linux-only source.
  - Tests:
    - `test_liteviewer_app` is now 35 tests: mode parsing and resolution, source
      precedence, portal value mapping, following palette changes, the menu
      switching every window, saved mode against the one-run override, and pixel
      checks that the welcome page and a document turn dark.
    - Its `main` points `DBUS_SESSION_BUS_ADDRESS` at a nonexistent socket, so
      the desktop's portal never decides a test.
  - Verified:
    - Linux Qt 6: `ctest -L MARKDOWN` 57/57; the app test passed 5 runs in a row.
    - Linux Qt 5: the liteviewer tests pass.
    - Auto screenshots on this machine are dark through the portal on both Qt 6
      and Qt 5, and light with no bus.
    - Live change, using a fake portal on a private `dbus-run-session` bus: dark,
      then `systemDarkChanged(light)`, then `systemDarkChanged(dark)`.
  - Not done:
    - The user's manual check of a real desktop switch.
    - The README theme note (Phase 8).
- 2026-11-29: Phase 5 done.
  - Zoom: View > Zoom In / Zoom Out / Actual Size, plus a permanent "N%" label in
    the status bar that follows `zoomChanged`. Zoom is per window for now; Phase 6
    saves it.
    - Gotcha: `MarkdownView` already owns Ctrl+=, Ctrl+-, Ctrl+0 (window
      `QShortcut`s) and Ctrl+wheel. A `QAction` with the same keys makes Qt treat
      them as ambiguous and fire neither.
    - So the menu items only show the keys after a tab in their text
      (`WithShortcutHint`) and register no shortcut. A test checks this.
  - `FindBar` under the view:
    - Edit > Find (Ctrl+F), Find Next (F3), Find Previous (Shift+F3); Enter and
      Shift+Enter in the field; Esc or Close hides it and keeps the selection.
    - It searches as you type (`incremental`) and has a Match case checkbox.
    - The status shows "3 of 12", ", continued from the top/bottom" on a wrap, or
      "No results". `FindStatusText` is a pure function; the match index is
      0-based in qlitehtml.
    - Next with an empty field opens the bar. Every new render clears the stale
      match status.
  - `OutlineDock`: a left dock, hidden by default and toggled by View > Outline
    (Ctrl+Shift+O, the dock's `toggleViewAction`).
    - The `QTreeWidget` is rebuilt on `outlineChanged` and fully expanded. A click
      or Enter calls `ScrollToAnchor`.
    - The nesting comes from the pure `OutlineParents(levels)`: skipped levels nest
      under the nearest shallower heading, and a document that starts at h2 gets h2
      roots.
  - Menus are now File, Edit, View. The central widget is a container holding the
    view and the find bar.
  - Tests:
    - `test_liteviewer_logic` is 38 tests (4 for the outline tree).
    - `test_liteviewer_app` is 45 tests: find stepping, wrap texts, match case,
      no results, clearing, open on an empty Next, Close, Esc (with the window
      activated), the status reset on a new render, the outline nesting and
      rebuild, click-to-scroll, the outline toggle, zoom actions with the label,
      and zoom items claiming no keys.
  - Verified:
    - Linux Qt 6: `ctest -L MARKDOWN` 57/57; the app test passed 5 runs in a row.
    - Linux Qt 5: the liteviewer tests pass.
    - A full-window grab (temporary test, since removed) shows the outline, the
      find bar ("1 of 7" with the match highlighted and scrollbar marks) and 110%.
  - Not done: a manual check of keyboard focus and the real Ctrl+wheel on a desktop.
- 2026-11-29: Phase 6 done.
  - `LiteViewerSettings`: typed getters and setters over one `QSettings`.
    - The default constructor uses the app's QSettings; an INI-path constructor is
      for tests.
    - Every getter validates: a bad theme means Auto, a bad bool falls back to the
      default, zoom outside 0.3-5.0 means 1.0, and a negative scroll means 0.
    - Keys: `theme_mode`, `recent_files` (old names kept), `view/*`,
      `session/{reopen_last_file,last_file,last_scroll}`,
      `window/{geometry,state}`.
  - App:
    - One `LiteViewerSettings` replaces the scattered `QSettings` calls.
      `--theme` still does not write.
    - New windows get the theme, view options, reopen flag and zoom before any
      content loads. They also get `restoreGeometry`/`restoreState` (window size
      and outline dock layout and visibility) from the window that was arranged
      last; cascading still applies.
    - Layout saving is debounced by 500 ms after `layoutChanged`, and flushed when
      that window closes and on app exit (`SaveNow`).
    - `layoutChanged` only fires while the window is visible and not closing:
      docks hide during close, and that must not be saved as "outline hidden".
    - Zoom: the last zoom set in any window becomes the zoom of new windows.
    - `OpenStartup(paths)` in `main`: given paths win. Otherwise the last document
      opens at its last scroll position (`OpenFileAt`, which Reload now uses too)
      when File > Reopen Last File at Startup is on (default) and the file is
      readable. Otherwise a welcome window. Hand-offs never reopen.
    - The last document is written on `documentOpened` (scroll 0), so it survives
      a crash or a killed session.
    - Closing updates the scroll from the most recently active window. Without
      activation (offscreen), the last window to close decides. A window without
      a document changes nothing.
  - View menu switches (shared, saved): Code Line Numbers, Render Formulas,
    Render Mermaid Diagrams, GitHub-Style Admonitions (default: MPE callouts).
  - File > Print... (Ctrl+P, `QPrintDialog` then `MarkdownView::Print`) and Export
    as HTML... (Ctrl+Shift+E, suggesting `<name>.html` next to the source). Both are
    disabled without a document. `PrintTo` and `ExportHtmlTo` are public so tests
    skip the dialogs. The app links `PrintSupport`.
  - Tests:
    - `test_liteviewer_app` is now 58 tests, including 4 for settings
      (defaults, round trip, bad values, old key names).
    - App tests cover: view options shared and saved, zoom for new windows,
      reopening at the scroll position, reopen off or a gone file giving a
      welcome window, paths beating the last document, the layout (size and
      outline) surviving close, the last document saved on open, Export HTML
      content, Print to a real PDF (`%PDF` header), and actions disabled without
      a document.
    - The test `main` clears QSettings before every test (a gtest listener).
  - Verified:
    - Linux Qt 6: `ctest -L MARKDOWN` 57/57; the app test passed 5 runs in a row;
      the smoke run exits 0.
    - Linux Qt 5: the liteviewer tests pass and the smoke run exits 0.
  - Not done: a manual check of the print dialog, the export dialog and the
    restored window position on X11/Windows (Wayland ignores positions).
- 2026-11-29: Phase 7 done, except the optional zh_CN translation (deferred:
  the maintainer reads English only, so no one could review it).
  - History: the pure `ReadingHistory` has back and forward stacks of
    `ReadingLocation {path, scroll}`, capped at 100. Pushing from an empty path is
    ignored, an identical push is not repeated, and a new navigation clears
    Forward.
    - Recorded: in-page `#anchor` links, `.md` links, outline jumps (the outline
      dock now emits `headingActivated` and the window navigates), File > Open,
      Open Recent and drops.
    - Not recorded: startup, hand-off, Reload, live reload, and failed opens.
    - Go > Back (`QKeySequence::Back`, Alt+Left) and Forward (Alt+Right) restore
      the file and scroll position (`OpenFileAt`, or `SetScrollPosition` within the
      same file).
    - Not done: the mouse back/forward buttons.
  - Icons:
    - Original 24 px stroke SVGs (open, back, forward, zoom-in, zoom-out, find,
      outline) in `resources/liteviewer.qrc`, drawn with `currentColor`.
    - `svg_icons` replaces it with the palette's ButtonText (Active and Disabled)
      and renders through `QSvgRenderer`, so no SVG icon-engine plugin is needed.
      The icons are re-tinted on `PaletteChange`.
    - App icon: `icons/qtmdview.svg` (a page on a blue rounded square). It is set
      through `QApplication::setWindowIcon(AppIcon())`, plus `resources/qtmdview.ico`
      (7 sizes, rendered with QtSvg and packed with PIL) and `qtmdview.rc` for the
      Windows executable.
  - Toolbar (`liteviewer_tool_bar`, not movable): Open | Back Forward | Zoom out,
    Zoom in | Find, Outline. View > Toolbar toggles it, and its visibility is part
    of the saved window state.
  - Help > About qtmdview: version from `QLITEMD_VERSION` (`PROJECT_VERSION`), the Qt
    runtime and build versions, MIT plus a third-party pointer to NOTICE. Also
    About Qt.
  - Menus: File, Edit, View, Go, Help.
  - Focus:
    - Library fix: `MarkdownView` now sets `setFocusProxy(html_)`. A host's
      `view->setFocus()` used to focus the wrapper, so PageDown, arrows and Ctrl+C
      did not reach the page. This also affects `qt_md_viewer` and observatory,
      which call `view_->setFocus()`.
    - New test `MarkdownViewFocusTest` in `test_markdown_view_actions`.
    - The window focuses the page on open; the find bar hands focus back on close.
  - Tests:
    - `test_liteviewer_logic`: 43 tests (5 for history).
    - `test_liteviewer_app`: 65 tests: history across files, undoing outline jumps,
      a failed open not counting as navigation, Back/Forward enabled state,
      toolbar icons, `TintSvg`, `AppIcon`, objectNames on our widgets (Qt's
      untitled menu-bar overflow popup excluded), page focus on open, and the
      Help actions.
  - Verified:
    - Linux Qt 6: `ctest -L MARKDOWN` 57/57; the app test passed 5 runs in a row.
    - Linux Qt 5: the liteviewer tests and the markdown_view actions test pass.
    - Light and dark window grabs (temporary test, since removed) show the
      toolbar tinted from the palette and Forward greyed out.
  - Not done:
    - Windows `.rc` and icon build (needs the Windows build in Phase 8).
    - A manual look at the About box.
    - The zh_CN translation.
- 2026-11-29: Phase 8 done (committing and the first CI run are up to the user).
  - Install:
    - The `Runtime` component installs `bin/qtmdview`; Windows runs `windeployqt`
      on `qtmdview.exe`, like `qt_md_viewer`.
    - Linux sets `INSTALL_RPATH "$ORIGIN/../lib;$ORIGIN"`.
    - Windows development launcher: our own `run_qtmdview.bat.in` (CRLF) sets PATH
      and QT_PLUGIN_PATH, does not cd, and runs `%~dp0qtmdview.exe`. The shared
      `configure_run_script` stays unused because it launches `./<target>` and cds
      into bin/.
  - Pre-existing bug found and fixed:
    - The prebuilt resvg, merman and ratex `.so` files have no SONAME, so every
      Linux binary linking them (qtmdview, the tests, `libqlitemd_mdhtml_c.so`, SDK
      consumers) recorded their absolute source-tree path in DT_NEEDED.
    - Fix: `IMPORTED_NO_SONAME TRUE` on the top-level imported targets (non-Windows)
      and in `qlitemdConfig.cmake.in` (the Linux branch now creates
      `qlitemd::ratex` and `qlitemd::merman` imported targets), plus
      `INSTALL_RPATH "$ORIGIN"` for `qlitemd_mdhtml_c`.
    - Verified: no absolute NEEDED in the build or the install (Qt 6 and Qt 5). The
      installed `qtmdview --smoke` exits 0 with the libraries resolved from
      `stage/lib`. An `examples/minimal` consumer built against the stage records
      `libratex_ffi.so`/`libmerman_ffi.so` and runs.
  - CI (`build.yml`):
    - Windows (both matrix rows): "Smoke qtmdview" from build/bin (offscreen), and
      "Smoke installed qtmdview" from stage/bin after copying `qoffscreen.dll`,
      which `windeployqt` does not deploy.
    - Linux: "Smoke qtmdview", and "Smoke installed qtmdview", which also fails if
      `readelf` shows an absolute NEEDED path.
    - Existing steps already cover the tests (`-L MARKDOWN`) and clang-format
      (apps/tests).
    - The YAML parses; nothing has been pushed yet, so the CI run itself is
      unverified.
  - Docs:
    - README and README.zh-CN: a nav link, `run_qtmdview.bat`, the
      `QLITEMD_BUILD_QT_MD_LITEVIEWER` option, the corrected `QLITEMD_QT_MAJOR`
      default (it still said Qt 5), install notes, a new "Lightweight viewer
      (qtmdview)" section (CLI, single instance, features, the Linux theme and
      portal note, the settings location), layout entries, and known limitations.
    - CLAUDE.md: code structure for the app and tests, and a pitfall entry for
      NO_SONAME and the install RPATH.
    - CHANGELOG Unreleased: Added qtmdview; Changed focus proxy and English widget
      messages; Fixed SONAME and RPATH.
  - Not done (separate decisions): shipping qtmdview in the release or installer,
    `.md` file associations (`.desktop` MIME entry, Windows registry), the zh_CN
    translation, and the mouse back/forward buttons.
- 2026-11-29: body text 14px instead of the library's 15px. It comes from
  `resources/liteviewer.css` (qrc), which is appended to both themes with
  `AppendThemeStyleSheet`, so the shared themes and `qt_md_viewer` are unchanged.
  Headings scale with it (em); code stays 13px. Test: the same document lays out
  shorter than in a bare `MarkdownView`.
- 2026-11-30: View > Fonts (`FontsDialog`): text and code family and size,
  previewed live in every window, restored on Cancel, saved under `fonts/*`
  (default fields are removed, not written). The 14px default moved from
  `resources/liteviewer.css` (deleted) to `kLiteViewerTextSizePx`, applied
  through `MarkdownView::SetDocumentFonts`, so formulas and diagram labels
  follow it too. Tests: settings round trip and default removal, dialog
  preview/cancel/OK/Restore Defaults.
- 2026-11-30: executable renamed from `mdview` to `qtmdview`, everywhere the
  name appears: window titles, About, the settings file
  (`~/.config/qlitemd/qtmdview.conf`), the instance socket (`qtmdview-...`),
  icon/desktop/rc resources, `run_qtmdview.bat`, and the release workflow
  (`qtmdview-release.yml`, tags `qtmdview-vX.Y.Z`). Settings saved under the
  old name are not migrated.
- 2026-12-01: release tags are now `vX.Y.Z` (the library's `release.yml` is
  manual only), and `qtmdview-ci.yml` builds and tests on pushes to master.
  Fixes for the first release run: `build.yml` still ran `mdview`; the layout
  debounce test now wraps regardless of the runner's CJK glyph widths; the
  inline-code size test compares at 40px, where Windows hinting cannot round
  13.5px and 15px Consolas to the same advance; and `MarkdownView` also
  watches the file's folder, because Qt's Windows watcher drops in-place
  saves whose new modification time NTFS publishes only on close.
- 2026-12-21: the repository was reduced to `qtmdview`. `qt_md_viewer`,
  observatory, the examples, the SDK, the C API and `build.yml`/`release.yml`
  are gone, so mentions of them above are history. The widget's old renderers
  are gone too; their unique tests moved to `tests/mdhtml`.
