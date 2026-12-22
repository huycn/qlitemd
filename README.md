# qtmdview

**A lightweight Markdown viewer for Linux and Windows, without a browser
engine.**

It renders GitHub-flavored Markdown with highlighted code, formulas and
Mermaid diagrams in a plain Qt widget. There is no WebEngine, Chromium or
Node.js at runtime.

[![CI](https://github.com/huycn/qlitemd/actions/workflows/qtmdview-ci.yml/badge.svg?branch=master)](https://github.com/huycn/qlitemd/actions/workflows/qtmdview-ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![Qt](https://img.shields.io/badge/Qt-5.12%2B-green.svg)](#requirements)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](#requirements)

This repository began as a fork of
[qyslamd/qlitemd](https://github.com/qyslamd/qlitemd), a Markdown rendering
library with several applications. It now keeps only `qtmdview` and the parts
of the library that it uses.

## Usage

```bash
qtmdview [files...]          # one window per file; no file: reopen the last one
qtmdview --theme dark a.md   # auto | light | dark, for this run only
qtmdview --new-instance a.md # separate process instead of the running one
qtmdview --smoke a.md        # render, then exit 0 (CI)
qtmdview --screenshot out.png a.md
```

- One process per user owns every window, so the render service, QuickJS
  runtimes and caches load once (about 21% less memory than three separate
  processes for three documents). A second `qtmdview a.md` hands the file to the
  running instance over a local socket and exits. The socket lives in a
  directory only the user can write (`$XDG_RUNTIME_DIR` on Linux), and both
  ends check that the peer runs as the same user.
- Opening a file from inside a window (File > Open, Open Recent,
  drag-and-drop, a relative `.md` link) replaces that window's document;
  `http(s)`/`mailto` links open in the desktop browser.
- Live reload, Back/Forward (Alt+Left/Right), zoom, a find bar (Ctrl+F, F3),
  a heading outline (Ctrl+Shift+O), print and HTML export, View menu switches
  for code line numbers, formulas, Mermaid and GitHub-style admonitions.
- View > Fonts sets the text and code font family and size (default: the
  theme's fonts, with 14px text). Formulas and Mermaid labels follow the
  text size, and Mermaid labels use the text family. Edits preview live in
  every window; Cancel restores the previous fonts.
- Themes: View > Theme picks Auto, Light or Dark. Auto follows the desktop:
  on Linux it reads the `color-scheme` preference from xdg-desktop-portal
  first, because Qt's own platform theme can disagree (the KDE theme reports
  Light when `kdeglobals` sets no color scheme). Without a portal it uses
  Qt's color scheme (Qt 6.5+) and then the palette. On GNOME and tiling
  compositors, install `xdg-desktop-portal` (with the GTK or GNOME backend)
  so the preference is visible. The window frame and menus follow the Qt
  platform theme, not the document theme.
- Settings (theme, view switches, fonts, zoom, window layout, recent files,
  last document and scroll position) are stored in the user's `qtmdview` settings
  file (`~/.config/qlitemd/qtmdview.conf` on Linux).

## Features

- **GFM Markdown**: tables, task lists, strikethrough, autolinks, footnotes
  and callouts through md4c. MPE callouts are the default; GitHub admonitions
  are a View menu switch.
- **Syntax highlighting**: highlight.js in QuickJS with all 194 upstream
  languages, registered on first use.
- **Formulas**: inline `$...$` and display `$$...$$` as SVG. RaTeX renders
  them natively; a formula it rejects is retried with MathJax in QuickJS.
- **Mermaid diagrams**: native merman, with mermaid.js in QuickJS for diagrams
  it rejects.
- **Images**: local files and `data:` URIs. An image that cannot be shown
  becomes a small label with its alt text.
- **Caching**: rendered formulas and diagrams are kept as PNGs on disk.

## Architecture

```text
Markdown -> src/mdhtml (no Qt) -> HTML + SVG assets
              |-- md4c: parsing
              |-- highlight.js: code            (QuickJS)
              |-- RaTeX / MathJax: formulas     (native / QuickJS)
              `-- merman / mermaid.js: diagrams (native / QuickJS)
         -> src/markdown_view (Qt widget)
              |-- resvg or QtSvg: SVG -> pixmaps
              `-- qlitehtml / litehtml: layout and painting
         -> apps/qt_md_liteviewer (qtmdview)
```

Rendering runs on worker threads. Each render has a request id, so results of
an outdated render are dropped. The JavaScript is compiled to QuickJS bytecode
at build time.

More detail: [architecture](docs/architecture.md),
[rendering pipeline](docs/rendering.md), [diagnostics](docs/diagnostics.md).

## Requirements

- CMake 3.19 or newer and Ninja
- A C++17 compiler
- Qt 5.12 or newer, or Qt 6, with Core, Gui, Widgets, Svg, Network and
  PrintSupport, plus Test for the tests and DBus on Linux

CI builds and tests Qt 6.8.3 on Windows x64 (MSVC) and Ubuntu 22.04.

## Build

On Windows, run this from a Visual Studio developer prompt.

```bash
cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_PREFIX_PATH=/path/to/Qt/6.8.3/gcc_64
cmake --build build
```

On Linux, run `build/bin/qtmdview`. On Windows, run
`build/bin/run_qtmdview.bat`, which puts Qt on `PATH` first.

[`build.bat`](build.bat) wraps the common Windows builds:
`build.bat [-a x86|x64] [-t relwithdebinfo|debug|release] [--tests on|off] [-j N]`.
It sets up Visual Studio and uses Qt 5.15.2 for x86 or Qt 6.8.3 for x64.

Options:

- `QLITEMD_QT_MAJOR`: `6` or `5` (default: Qt 6 when CMake finds it,
  otherwise Qt 5)
- `QLITEMD_BUILD_TESTS`: build the tests (default `ON`)
- `QLITEMD_INSTALL`: generate install rules (default `ON`)
- `QLITEMD_SVG_BACKEND`: `resvg` (default) or `qtsvg`; falls back to `qtsvg`
  when the platform has no resvg binary

RaTeX, merman and resvg are prebuilt under `3rdparty/`, so a build needs no
Rust. Platforms without them use the QuickJS and QtSvg paths.

## Test

```bash
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure -L MARKDOWN
```

## Install

```bash
cmake --install build --prefix <prefix>
```

There are two components: `Runtime` (`bin/qtmdview` and the native backends,
plus the Qt runtime through `windeployqt` on Windows) and `Licenses`. On Linux
the backends go to `lib/`, where the binary finds them through an
`$ORIGIN`-relative RUNPATH.

## Releases

A tag `vX.Y.Z`, equal to the CMake project version, releases a portable
Windows x64 zip and a Linux x86_64 AppImage
(`.github/workflows/qtmdview-release.yml`). Pushes to `master` are built and
tested by `qtmdview-ci.yml`.

## Layout

- `apps/qt_md_liteviewer/`: the `qtmdview` application
- `src/markdown_view/`: the Qt widget (`qlitemd::markdown_view`)
- `src/mdhtml/`: the Qt-free core (`qlitemd_mdhtml`)
- `resources/`: theme CSS, JS payloads and their licenses
- `tests/`: headless GoogleTest suites for the three parts above
- `scripts/`: changelog extraction and the highlight.js entry generator
- `3rdparty/`: pinned dependencies; `3rdparty/patches/` records local patches
- `docs/`: architecture, rendering and diagnostics notes

## Known limitations

- Remote images are not downloaded.
- Printing slices the page layout, so a very long element can be split across
  pages.

## Third-party libraries

qtmdview would not exist without these projects. Thank you to their
maintainers and contributors.

| Project | Version | Used for | License |
| --- | --- | --- | --- |
| [litehtml](https://github.com/litehtml/litehtml) | 0.10 (snapshot) | HTML/CSS layout | BSD-3-Clause |
| [qlitehtml](https://github.com/qtproject/qlitehtml) | 1.0 (snapshot) | Qt widget bridge | BSD-3-Clause |
| [md4c](https://github.com/mity/md4c) | 0.6.0 (+ `[~]`/`[-]` task patch) | Markdown parser | MIT |
| [quickjs-ng](https://github.com/quickjs-ng/quickjs) | 0.18.0 | JavaScript runtime (MathJax and mermaid.js fallback) | MIT |
| [RaTeX](https://github.com/erweixin/RaTeX) | 0.1.16 | Native TeX to SVG | MIT |
| [gumbo-parser](https://github.com/google/gumbo-parser) | bundled with litehtml | HTML5 parser | Apache-2.0 |
| [highlight.js](https://highlightjs.org/) | 11.13.0 | Syntax highlighting (194 languages, lazy) | BSD-3-Clause |
| [MathJax](https://www.mathjax.org/) | 3.2.2 (mathjax-full) | TeX to SVG | Apache-2.0 |
| [merman](https://github.com/Latias94/merman) | 0.13.1 | Native Mermaid rendering | MIT OR Apache-2.0 |
| [resvg](https://github.com/linebender/resvg) | 0.51.0 | SVG rasterization | Apache-2.0 OR MIT |
| [Mermaid](https://mermaid.js.org/) | 11.16.0 | Diagram fallback (QuickJS) | MIT |
| [mermaidx](https://github.com/MohammadRaziei/mermaidx) | 0.9.5 | Payload extraction / DOM shim | MIT |
| [GoogleTest](https://github.com/google/googletest) | 1.18.0 | Tests | BSD-3-Clause |
| [Qt](https://www.qt.io/) | 5.12+ / 6.x | Application framework (external) | LGPLv3 / GPLv3 / commercial |

Versions are the snapshots vendored in this repository; upstream projects may
have newer releases. Full license texts are in [NOTICE](NOTICE) and, after
installation, under `licenses/`.

## Development note

The code in this repository is largely AI-generated. The maintainer provided
the design goals, constraints and review; an AI coding assistant produced and
iterated on the implementation. Commit history does not add AI co-author
trailers. The maintainer is responsible for the final decisions and validation.

## License

qlitemd's own code is MIT. Third-party components keep their licenses; see
[NOTICE](NOTICE).
