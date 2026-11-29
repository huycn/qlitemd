# qt_md_liteviewer: plan

Status: Phases 1-2 done; next is Phase 3. Update the **Progress** section at the end of every session.

## Goal

A small but complete Markdown viewer that runs on Linux and Windows:

- folder `apps/qt_md_liteviewer/`, CMake target `qt_md_liteviewer`, executable `mdview`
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
- a manual run of `mdview`,
- a line in **Progress**.

### Phase 1: Skeleton and build wiring
- [x] Add the `QLITEMD_BUILD_QT_MD_LITEVIEWER` option and `add_subdirectory` in the
      top-level CMake.
- [x] Add `apps/qt_md_liteviewer/CMakeLists.txt` with `OUTPUT_NAME mdview`, output to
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
- Done when `mdview README.md` renders on Linux Qt 6, `mdview --smoke README.md` exits 0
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
- [ ] Back/forward history (Alt+Left/Right) for in-app link navigation (optional,
      moved to Phase 7).
- [x] Verify the built-in live reload: edit the file and the view updates, keeping its
      scroll position.

### Phase 3: Single instance and multiple windows
- [ ] Measure first: compare 3 separate processes against 1 process with 3 windows
      (peak and steady memory for the same 3 documents). Record the numbers in
      **Progress**. This is the baseline for the expected saving.
- [ ] `SingleInstance`:
  - The server name is per user (for example `mdview-<user name hash>`).
  - The client connects; on success it sends a message with its working directory, the
    absolute file paths and the activation token, waits for an acknowledgement, and the
    process exits 0.
  - If the connection fails, the process becomes the server. A stale socket left by a
    crash is cleared with `QLocalServer::removeServer()` before `listen()`. If `listen()`
    loses a race, it retries the client path once.
- [ ] Message format: versioned, length-prefixed UTF-8 JSON
      (`{"v":1,"cwd":...,"files":[...],"token":...}`). Keep parsing and encoding as pure
      functions.
- [ ] `LiteViewerApp::OpenPaths()` opens one window per path. New windows are cascaded from
      the active one, raised and activated.
- [ ] Window activation:
  - Wayland: forward `XDG_ACTIVATION_TOKEN` from the client environment and apply it
    (Qt 6 xdg-activation) before `requestActivate()`. Otherwise the window may open
    behind others; that is acceptable as a fallback.
  - X11 and Windows: `raise()` and `activateWindow()`.
- [ ] File > New Window (Ctrl+N); Close Window (Ctrl+W); Quit (Ctrl+Q) closes all.
- [ ] `--new-instance` flag; `--smoke` and `--screenshot` imply it, so CI never talks to
      a user's running instance.
- [ ] Link `Qt::Network` (`QLocalServer` lives there) in the app's CMake.
- [ ] Tests:
  - Message encode/decode round-trip, including rejecting bad or short messages.
  - Server/client hand-off in one test process with a unique server name.
- Done when, with a running `mdview`, `mdview a.md b.md` opens two new windows in the
  same process (check with `pgrep mdview`), and a crash followed by a relaunch still
  works.

### Phase 4: Themes
- [ ] `ThemeFollower`:
  - On Qt 6.5 and later, `QStyleHints::colorScheme()` and `colorSchemeChanged`.
  - Otherwise, palette lightness (`Window` < 128) and `ApplicationPaletteChange`.
  - It emits `themeChanged(MarkdownTheme)`.
- [ ] View > Theme: Auto / Light / Dark (a radio group). `--theme light|dark|auto`
      overrides it for one run.
- [ ] Unit test for the mode/scheme -> `MarkdownTheme` mapping. Keep it a pure function
      so no platform is needed.
- [ ] Manual check: switch the desktop to dark (KDE / GNOME through the portal) and
      confirm that the window and the content follow it live.
- Note: on GNOME/Hyprland, Qt only sees dark mode through xdg-desktop-portal or the gtk3
  platform theme. Document this in the README.

### Phase 5: Reading tools
- [ ] Zoom: Ctrl+= / Ctrl+- / Ctrl+0 and Ctrl+wheel. The current zoom shows in the
      status bar.
- [ ] `FindBar`:
  - Ctrl+F opens it and Esc closes it.
  - Searches as you type (incremental).
  - Enter/F3 goes to the next match, Shift+F3 to the previous one.
  - Shows "3 of 12" and a wrap notice.
  - Has a case-sensitive toggle.
- [ ] `OutlineDock`: a heading tree built from `outline()`, refreshed on `outlineChanged`.
      Clicking a heading calls `ScrollToAnchor`. Toggle it with Ctrl+Shift+O.
- [ ] Tests:
  - Outline -> tree building (level nesting) as pure logic.
  - The find-bar state, using QtTest offscreen.

### Phase 6: Settings and output
- [ ] `LiteViewerSettings` in QSettings: window geometry and state, theme mode, zoom,
      outline visibility and recent files.
- [ ] Settings are shared by all windows in the instance. Window geometry is saved from
      the last window that moved or resized; new windows cascade from it.
- [ ] When the main instance starts with no file argument, reopen the last file (on by
      default) and restore its scroll position after `renderFinished`.
- [ ] Print (Ctrl+P), which needs `Qt::PrintSupport`, and Export HTML (Ctrl+Shift+E).
- [ ] View menu toggles that call existing widget setters: code line numbers, formula
      on/off, Mermaid on/off, GitHub vs MPE admonitions.
- [ ] Tests: round-trip settings through a temp INI file.

### Phase 7: Polish
- [ ] Back/forward history (Alt+Left/Right) for in-app link navigation (moved from
      Phase 2).
- [ ] App icon (SVG in qrc, plus a Windows `.rc` icon) and an About dialog with version
      and licenses.
- [ ] Toolbar (optional): Open, Back/Forward, Zoom, Find, Outline. Icons switch with the
      theme.
- [ ] Check keyboard focus and tab order. Give every widget an `objectName`.
- [ ] (Optional) zh_CN translation through the same lrelease pattern as observatory.

### Phase 8: Integration and docs
- [ ] Install rules: the `Runtime` component installs `mdview`; on Windows, run
      `windeployqt` as `qt_md_viewer` does.
- [ ] CI (`.github/workflows/build.yml`):
  - Linux job builds liteviewer and runs `mdview --smoke` offscreen.
  - Windows jobs do the same.
- [ ] Docs:
  - README and README.zh-CN: a new "Apps" entry, build/run instructions and the Linux
    theme note.
  - CLAUDE.md: code structure and the option.
  - CHANGELOG entry.
- [ ] (Later, separate decision) ship `mdview` in the release or installer.

## Decisions

- Window model: **single instance, one window per launched file**.
  - The first `mdview` becomes the main instance and owns every window. All windows share
    one process, so the render service, the QuickJS runtimes and the caches are loaded
    once.
  - Launching `mdview <files>` again hands the paths to the main instance, which opens
    one new window per file, and the second process exits.
  - `mdview` with no file opens one empty window.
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

- 2026-11-29: plan written. Name agreed: `qt_md_liteviewer` / `mdview`. No code yet.
- 2026-11-29: decided the window model (one window per launch; in-app opens reuse the
  window). File associations come later.
- 2026-11-29: replaced that with a single instance with one window per launched file (new
  Phase 3); later phases renumbered 4-8.
- 2026-11-29: Phase 1 done.
  - Added the `QLITEMD_BUILD_QT_MD_LITEVIEWER` option (on at top level; off with
    CORE_ONLY or no widget), `apps/qt_md_liteviewer` (`main.cpp`, `LiteViewerApp`,
    `LiteViewerWindow`) and `tests/qt_md_liteviewer` (5 tests).
  - Linux Qt 6: `ctest -L MARKDOWN` 55/55 passed; `mdview --smoke` and `--screenshot`
    work.
  - Linux Qt 5: builds; the test and smoke run pass.
  - There is no run script, because `configure_run_script` launches `./<target>` and
    cds into bin/, which breaks relative file arguments. Revisit in Phase 8 for
    Windows.
  - Not done: an interactive windowed run (the user checks), and a Windows build.
- 2026-11-29: renamed liteview -> liteviewer everywhere (folders, files, classes, CMake option
  `QLITEMD_BUILD_QT_MD_LITEVIEWER`, objectNames). The executable stays `mdview`.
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
