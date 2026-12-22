# Changelog

All notable, user-visible changes are documented here. Releases before
0.5.0 are kept to one line each; see git history or that tag's GitHub
Release for details.

## 1.0.0 - 2026-12-21

### Added

- `qtmdview` (`apps/qt_md_liteviewer`, option `QLITEMD_BUILD_QT_MD_LITEVIEWER`,
  on at top level): a lightweight viewer built only on `markdown_view` and
  Qt Widgets, for Linux and Windows, Qt 5.12+ and Qt 6. One process per user
  owns every window; later launches hand their files over a user-private
  local socket. It has recent files, live reload, Back/Forward, zoom, a
  find bar, a heading outline, print, HTML export, View menu rendering
  switches, Auto/Light/Dark themes (Auto follows the xdg-desktop-portal
  preference on Linux), saved window layout and reopening of the last
  document. The `Runtime` install component includes it; CI builds it and
  runs `--smoke` from the build tree and from the install on Linux and
  Windows.
- Task lists (`- [x]` / `- [ ]`) render as checkboxes in place of the
  bullet, like GitHub; before, litehtml dropped md4c's `<input>` and showed
  plain bullets. `- [~]` marks a partly done task (an orange box with a
  dash) and `- [-]` a dropped one (an empty, faint box like a disabled
  checkbox; the item's text is struck through and muted). Both come from a local md4c patch; GFM
  itself only knows `x` and space.
- Table body rows alternate their background in both themes.
- Document font settings: `MarkdownView::SetDocumentFonts(MarkdownFonts)`
  sets the text and code family and size on top of any theme or host
  stylesheet. The text size also sizes formulas (keeping their 16:15 ratio
  to text) and diagram labels, and diagram labels use the text family;
  flowchart wrap widths scale with the size so labels wrap at the same
  words. `qtmdview` has View > Fonts, a dialog that previews every edit in
  all windows, restores on Cancel and saves only fields that differ from
  the default.

### Changed

- Updated bundled libraries: quickjs-ng 0.18.0, highlight.js 11.13.0 (adds
  Odin, 194 languages), MathJax 3.2.2; GoogleTest 1.18.0 for the tests.
- Updated native backends: merman 0.13.1, RaTeX 0.1.16, resvg 0.51.0. In
  Mermaid diagrams, bold and italic Markdown labels are drawn as such, class
  inheritance arrows are hollow, and mindmaps spread to both sides instead of
  downwards.
- Release binaries (installer, PDB archive, core SDK) are built with
  Qt 6.8.3 x64 instead of Qt 5.15.2; the installer requires Windows 10 or
  later. Qt 5.12-5.15 remains a supported build configuration.
- Without `-DQLITEMD_QT_MAJOR`, CMake now picks Qt 6 when it can find one
  and falls back to Qt 5; pass `-DQLITEMD_QT_MAJOR=5` to force Qt 5 when
  both kits are visible. Existing build directories keep their cached value.
- `MarkdownView` forwards focus to its page (`setFocusProxy`), so a host's
  `view->setFocus()` lets scrolling keys and Ctrl+C reach the document.
- The widget's own load, reload, export and parse messages and the code
  block "Copy" link are in English.
- Default font stacks follow the common browser choices for Latin text:
  `"Segoe UI", "Noto Sans", Helvetica, Arial, "Liberation Sans",
  sans-serif` for text (was MiSans / Microsoft YaHei first) and
  `"SF Mono", Menlo, Consolas, "Liberation Mono", "DejaVu Sans Mono",
  monospace` for code. Qt still falls back per glyph for CJK text.
- Mermaid labels are drawn in the body text family instead of a
  CJK-capable font picked for diagrams.
- The dark theme's body text is `#c9d1d9` instead of `#e6edf3`, and
  formulas follow it.
- Footnotes are sized relative to the body text (0.867em) instead of a
  fixed 13px.
- The light and dark themes no longer cap the text column at 980px: the
  page fills the view, with less padding around it (16px/24px instead of
  24px/48px). Hosts that want a
  reading column set `.md-page { max-width: ...; margin: 0 auto; }` (as
  `qt_md_viewer`'s reading-width setting already does).

### Removed

- This repository now contains only `qtmdview` and the code it uses. Gone are
  `qt_md_viewer`, `qt_md_observatory`, the shell demos and the examples, with
  their dependencies FluentUI, QWindowKit and qmsetup; the Windows installer
  and the upstream release workflows.
- The SDK: the `Development` install component, the CMake package config, the
  Qt source package and the shared C API (`qlitemd_mdhtml_c`). The core and
  the widget are now internal libraries.
- The CMake options `QLITEMD_BUILD_QT_MD_VIEWER`,
  `QLITEMD_BUILD_QT_MD_OBSERVATORY`, `QLITEMD_BUILD_QT_MD_LITEVIEWER`,
  `QLITEMD_BUILD_QT_WIDGET`, `QLITEMD_BUILD_SHELL_DEMOS` and
  `QLITEMD_CORE_ONLY`; `qtmdview` is always built.
- The widget's old renderers, which duplicated the core. Output is unchanged.

### Fixed

- An image that cannot be shown (a remote `http(s)` URL, which the viewer
  never fetches, or a local file that is missing, unreadable or outside the
  document folder) now shows as a small label with its alt text, or its
  file name. Before, it kept the size its `width`/`height` declared and
  left a blank area, a whole screen for a large README banner. HTML export
  still writes the original `<img>`.
- Live reload on Windows: `MarkdownView` also watches the file's folder.
  Qt's Windows watcher reports a file only when its modification time
  changed, and NTFS can publish that time only after the change notification
  was handled, so in-place saves (Notepad and the like) were missed. A
  folder change now re-reads the file after 200 ms and reloads only if the
  text differs.
- Inline code renders at 0.9em instead of the full body size, where its
  monospace glyphs looked larger than the surrounding text (most visible
  in tables). Fenced code blocks keep their fixed 13px.
- Mermaid labels use the body text size (15px by default) instead of
  Mermaid's 16px default, under both backends. The size is part of the
  render cache key, so diagrams cached at the old size are re-rendered.
- Table text uses the body font size. litehtml's default stylesheet resets
  tables to `font-size: medium` (16px, a browser quirks-mode rule), so
  tables rendered larger than the surrounding text; the light and dark
  themes now set `font-size: inherit` on `table`.
- Table, blockquote and rule borders render at their CSS width: a 1px table
  border is now one crisp pixel. qlitehtml drew each border with a pen
  centred on the box edge, smearing it over two pixels, and litehtml
  rounded a box's position and size separately, which left some collapsed
  row borders 2px apart (patches `qlitehtml/0014`, `litehtml/0001`).
- Linux binaries no longer record the absolute source-tree path of the
  prebuilt resvg, merman and RaTeX libraries (they have no SONAME). The
  imported targets, and the installed package config, now use
  `IMPORTED_NO_SONAME`; `qlitemd_mdhtml_c` and `qtmdview` get an
  `$ORIGIN`-relative install RPATH, so installed and relocated binaries
  find the libraries next to them.

## 0.9.0 - 2026-11-27

### Added

- The document bar carries an export menu (HTML, PDF). Both actions stay in
  the File menu and the command palette; the button shares the same
  `QAction`s and yields first on narrow windows (hidden below 900 px).
- Settings now has a General page with `Reset Layout` and
  `Reset Preferences`. Resetting preferences keeps documents, bookmarks,
  recent files and reading positions.
- First launch without `qt_md_viewer.ini` uses a centered 1240x820 window
  and proportional three-column defaults; saved layouts always win.

### Changed

- `qt_md_viewer` uses an editor-style shell: the activity bar and sidebar
  reach the window's top edge, the Fluent title bar covers only the right
  column, and a top-left button (Ctrl+B) collapses the sidebar. The
  tab strip and document toolbar start at the sidebar edge.

### Fixed

- Restoring a session before the nested layout was shown could render the
  placeholder at a degenerate viewport and crash litehtml. The window is
  shown first, and splitter sizes are re-applied once on first show.

### Removed

- The standalone "New Tab" command: the File menu entry, the `Ctrl+T`
  shortcut and the tab strip context menu item are gone. Opening a file
  still creates a tab, and `Ctrl+O` remains the entry point.

## 0.8.0 - 2026-11-24

### Added

- A 42 px activity bar (matching the title bar height) on the left replaces the dock layout: documents,
  workspace search, bookmarks and render status share one side panel;
  clicking the active icon collapses or reopens it. View, panel and
  outline visibility are persisted (`sidebar_view`, `sidebar_visible`,
  `outline_visible`); `Ctrl+Shift+E/F/B/R` switch views and
  `Ctrl+Shift+O` toggles the outline.
- The side panel, content and outline live in a `QSplitter`; the
  activity bar stays fixed while the sidebar and outline widths can be
  dragged and are persisted (`sidebar_width`, `outline_width`).

### Changed

- The settings gear moved to the bottom of the activity bar; the document
  bar and welcome bar no longer carry their own copies.
- Search progress, hit count and the cancel button now sit in the line
  under the search box. The sidebar footer is gone, so the document tree
  and the page share the same bottom edge.

### Removed

- `QDockWidget`-based layout, its saved state and the dock entries in the
  View menu.

## 0.7.0 - 2026-11-24

### Added

- The document bar became a real `QToolBar` across the top of the window,
  above both docks, with a dedicated welcome bar (icon, workspace name,
  quick open).
- Search is split by scope: `Ctrl+F` finds within the current document
  (incremental, Enter/Shift+Enter, wrap hints); workspace search lives in
  the sidebar Search view behind `Ctrl+Shift+F` and starts disabled
  without a workspace.

### Changed

- Tabs are 38 px tall with a 4 px gap above them; the title bar grew to
  42 px. The trailing "+" button was removed.
- The window can shrink to 600 px (dock and welcome-card minimum widths
  reduced).
- The settings glyph became a gear; the welcome tab uses the colored app
  icon.

### Fixed

- The reader-appearance popup was constructed again after the P5 shell
  rework had left the button without a target.
- The very first welcome screen showed the document bar instead of the
  welcome bar.

## 0.6.0 - 2026-11-24

### Added

- Multi-tab viewer: every tab owns its history, scroll position, zoom,
  outline and bookmark state; the welcome tab is permanent at index 0;
  tabs reorder by dragging and `Ctrl+Tab` cycles them; the session stores
  `open_tabs + active`.
- Opening conventions: a plain click replaces the current tab,
  `Ctrl+click` or the middle button opens a new one; files outside the
  workspace no longer re-root it.
- The render-settings dock became a modeless dialog with a category list,
  stacked pages, cards and immediate apply-to-all-tabs.

### Changed

- The shell follows the three-tier layout: title bar with menu, tabs and
  window buttons; 32 px document bar; 26 px status bar; the path appears
  once.
- Tab appearance and metrics: 220x30 preferred / 36x26 minimum, rounded
  corners that flare on selection, hover overlay, loading spinner,
  hidden close buttons on narrow tabs, reload and reopen-closed-tab
  context actions.

### Fixed

- Closing a tab while its panels were still attached, session restore
  overwriting the remembered tabs, and secondary windows persisting the
  shared session.

## 0.5.0 - 2026-11-23

### Added

- File menu and quick-open gained "Unload workspace": it saves the reading
  position, clears the workspace and returns to the welcome page; recent
  files, bookmarks and positions survive and the next start does not
  restore the old workspace.

### Changed

- Theme-dependent SVG icons were split into light and dark sets;
  semantic icons stay single-set.
- `MarkdownView::ClearDocument()` and `NavigationHistory::Clear()` are
  public for hosts that unload a document.

## 0.4.0 - 2026-11-20

Syntax highlighting returned to highlight.js in QuickJS, dropping the
vendored tree-sitter core and 12 grammars; binaries roughly halved.

## 0.3.1 - 2026-11-20

Focus mode removed; the executable embeds its application icon.

## 0.3.0 - 2026-11-19

The viewer moved to `apps/qt_md_viewer` with multi-window support, its own
qrc icon set and the bundled MiSans font; fixed inverted caption-button
icons and the menu chevron overlap.

## 0.2.1 - 2026-10-29

The Qt source package ships merman so `add_subdirectory` consumers keep the
full Mermaid engine selection.

## 0.2.0 - 2026-10-29

Formula and Mermaid engines switch at runtime (native RaTeX/merman first,
QuickJS fallback) through `MdRenderOptions`.

## 0.1.0 - 2026-10-28

`add_subdirectory`-friendly widget layer, footnotes and selectable
admonition modes, a shared C ABI and the Avalonia validation harness.

## 0.0.3 - 2026-10-24

Reading experience: quick-open palette, reader-appearance popup, welcome
page, image lightbox, document-set tree, bookmarks and full-text search.

## 0.0.2 - 2026-10-23

Native prebuilt RaTeX/merman/resvg backends and the `RenderedImage`
pipeline (no base64 on the GUI thread).

## 0.0.1 - 2026-10-21

First public release: `MarkdownView`, QuickJS highlighting/formulas/Mermaid,
light and dark themes, outline, find, zoom, render cache, HTML/PDF export.
