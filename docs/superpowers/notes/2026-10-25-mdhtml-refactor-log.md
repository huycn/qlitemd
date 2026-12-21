# mdhtml refactoring log

Branch: `feature/qt-free-mdhtml`
Date: 2026-10-25

## S1 Core skeleton (done)

- Added `src/mdhtml` with the target `qlitemd_mdhtml`, which links only md4c and
  no Qt.
- Rewritten with std::string/std::string_view/std::vector:
  - md4c parsing and UTF-8 output;
  - extraction of `$…$` / `$$…$$` and filling in the placeholders;
  - GFM code blocks, code frame with copy link, optional line numbers;
  - callback for mermaid fences and fallback on failure;
  - heading slugs, suffixes for duplicates, ASCII ids, `data-md-slug`;
  - HTML escaping and unescaping, Unicode whitespace and common letter ranges,
    UTF-8 decoding.
- Design choices:
  - code blocks and headings are found by a hand-written scanner, to keep
    std::regex out of the core;
  - formula placeholder indices are parsed by hand, so overlong or invalid ones
    do not throw;
  - slugs fold ASCII case and keep CJK and common Unicode letters and digits;
    non-ASCII capitals are not folded yet (a table could be added later);
  - S1 has no built-in engines; `MdRenderResolver` injects highlighting, formula
    and Mermaid results, which makes unit tests without Qt easy.
- Tests: `tests/mdhtml`, 8/8 passed, no Qt linked.
- Still to do: tree-sitter highlighting, formula and Mermaid SVG, font metrics,
  thread pool, C API, moving the Qt adapter.

## S2 Syntax highlighting (done)

- Added `md_highlight.{h,cpp}`: tree-sitter parse + highlights query → HTML with
  short-class `<span>` elements, through
  `MdHighlightCode(code, language, cache)` and
  `MdHighlightRenderKey(code, language)`.
- 12 languages (bash/batch/c/cpp/css/go/html/java/javascript/json/python/rust)
  with their aliases, `cpp` inheriting the `c` query, and an
  `MdTreeSitterParserCache` per language, all as in the old Qt module.
- Queries no longer come from qrc: `cmake/embed_mdhtml_queries.cmake` turns
  `3rdparty/tree-sitter-lang/*/queries/highlights.scm` into C++ sources with raw
  string literals at build time, so the core does not need Qt's resource system.
- Predicates keep their old meaning (`#match?` needs all to match, `#eq?/#ne?`
  all or none, a missing capture skips the rule). `#is-not?` still follows the
  old equality rule, so JavaScript built-ins highlight byte-identically to the
  old version.
- `std::regex` has no inline flags. The queries only use `(?i)` at the start of
  a line, which becomes `icase` when compiled; the rest is within ECMAScript.
- Output contract unchanged: spans are balanced after splitting at `\n`;
  unregistered languages are only escaped; `'` becomes `&#x27;`, as in the old
  version and the theme CSS contract.
- Tests: `tests/mdhtml/md_highlight_test.cpp`, 10 passed; with S1 that makes 2
  test targets and 18 tests, all without Qt.

## S3 SVG engines (native part done, QuickJS to follow)

- Added `md_svg`: root element extraction (8 MiB limit), viewBox/px size
  parsing, formula colour injection (currentColor / root `<g>` fill). Only the
  `kPortable` profile; QtSvg compatibility stays in the adapter.
- Added `md_hash` with its own SHA-256. `MdAssetId` is the first 128 bits of the
  SHA-256 of kind+key, so asset ids are stable across processes.
- Added `md_font_metrics`: the `MdFontMetrics` injection interface and the
  deterministic `MdDefaultFontMetrics` (Latin widths by class, CJK/full-width
  1em, combining characters 0). An additional `Fingerprint()` is the font part
  of the Mermaid cache key.
- Added `md_formula`: `<svg>` from the RaTeX FFI with 16px font, padding 0 and
  stroke 0.6 as in the old pipeline; the size comes from the viewBox.
- Added `md_mermaid`: `<svg>` from native merman, with one engine handle each
  for light and dark. The text measurement callback now uses `MdFontMetrics` for
  single lines and word wrapping. No more PNG, 2x sampling or QtSvg
  post-processing.
- CMake links by backend: `qlitemd::ratex` only with
  `QLITEMD_FORMULA_BACKEND=ratex`, `qlitemd::merman` only with `mermaid`. The
  macros `QLITEMD_MDHTML_FORMULA_RATEX` and `QLITEMD_MDHTML_MERMAID_MERMAN` are
  PUBLIC for the tests.
- Verified locally with ratex + merman. The QuickJS paths (MathJax formulas,
  Mermaid JS bridge) are not compiled in the Windows build and are left for S3b,
  to be committed after a WSL/Linux build, so that no uncompiled code goes in.
- Tests: `test_mdhtml_svg` (11), `test_mdhtml_font_metrics` (6),
  `test_mdhtml_formula` (4), `test_mdhtml_mermaid` (3); all of MARKDOWN passed
  36/36.

## S3b QuickJS fallback (done)

- Added `md_js_runtime`, `js_runtime` ported to std: keeps bytecode loading,
  failing only once, first load time and the interrupt flag; logs nothing.
- Added `md_bytecode.h` and the qjsc rules in `src/mdhtml/CMakeLists.txt`: four
  JS payloads are compiled per build directory and built into the core, only
  with `QLITEMD_NEEDS_QUICKJS`.
- QuickJS formulas: MathJax `MathJaxAdapter.convert` → `<svg>`. The colour
  replaces currentColor; the size comes from `ex` (×8) or else the viewBox
  (×16/1000), as in the old pipeline.
- QuickJS Mermaid: ported the dom_shim bridge (`__measureText`,
  `__measureTextFull`, `__setSettled`), the `htmlLabels:false` setup, the
  `%%{init}%%` theme directive and the promise microtask pump (limits: 200,000
  jobs, 30 seconds). All measuring goes through `MdFontMetrics`.
- Top-level CMake: `src/mdhtml` moved after QuickJS/tree-sitter so that the qjsc
  and tree-sitter targets exist.
- Verified: in a second build directory `build_qt515_quickjs_x86` (Qt 5.15.2
  x86, quickjs for formulas and Mermaid, md_viewer off) all 6 mdhtml test
  targets passed; the original resvg+ratex+merman build still passed MARKDOWN
  36/36.

## S4 Threaded scheduling and C API (done)

- Added `md_pipeline`:
  - one coordinator thread per job (parse, collect, wait, assemble);
  - three permanent lanes (highlight/formula/mermaid), each worker with its own
    parser or engine state; 32 MB stacks on Windows through `_beginthreadex`;
  - tasks are deduplicated by a stable key; results are stored by `(kind,key)`
    and looked up in source order, so the order in which workers finish does not
    affect the HTML;
  - a bounded queue (256 by default) puts back-pressure on the coordinator;
  - progress callbacks run on the coordinator thread, and
    `completed/total/in_flight` is monotonic;
  - cancelling drops queued tasks when they are dequeued and stops QuickJS
    through its interrupt handler; native merman/RaTeX finishes the current
    image.
  - Design choice: font metrics belong to the pipeline, because the merman
    engine of a Mermaid worker binds them on creation. Worker counts are in
    `MdPipelineOptions` as well; `MdRenderOptions` only has what differs per
    render.
- Asset HTML: `<img src="qlitemd-asset:<id>" width=... height=...>` with
  `class="math-display"` for display formulas and `class="mermaid"` for Mermaid;
  `id` is the first 128 bits of the SHA-256.
- Added the synchronous C API `mdhtml_c.h`: pipeline and result handles,
  options and stats versioned by `struct_size`, accessors for assets and
  outline, font metrics callback.
- Added `QLITEMD_CORE_ONLY`: does not look for Qt or build
  qlitehtml/litehtml/spdlog/src/markdown/md_viewer, only mdhtml, md4c,
  tree-sitter, QuickJS and the core tests.
- CI: `core-only` job in `.github/workflows/build.yml` (ubuntu-24.04, no Qt,
  quickjs, all of ctest + format check).
- Tests: added `test_mdhtml_pipeline` (8) and `test_mdhtml_c_api` (3). 8/8
  passed in three configurations: local ratex+merman, local quickjs and local
  `build_core_only` (no Qt).

## S5 Moving the Qt adapter (done)

- `git mv` of `src/markdown` to `examples/md_viewer/qt_adapter`, with the
  relative paths in `markdown_res.qrc` adjusted. The target is still called
  `qlitemd_markdown` (installation and renaming follow in S6).
- `MarkdownView` now renders through `MdHtmlPipeline`:
  - `StartRender` dispatches a core job; a waiting thread only does
    `job->Wait()` and SVG rasterizing (QImage/PNG work off the GUI thread), and
    a queued invoke brings the result back to the GUI;
  - the waiting thread turns assets into the old `mj:f/<sha>`/`mj:m/<sha>`
    tokens and replaces `qlitemd-asset:<id>` in the HTML, so the public API,
    qlitehtml's pixmap callback and export need no changes;
  - the persistent PNG cache keeps its formula/mermaid keys and binary format;
    a hit skips rasterizing and counts as a disk hit;
  - `QtMdFontMetrics` is injected into the core pipeline: choice of CJK family,
    QFontMetricsF and font fingerprint as in the old mermaid path;
  - with the QtSvg backend, the adapter applies
    CleanSvg/InlineSvgCss/InlineSvgMarkers to Mermaid SVGs again; resvg gets the
    original SVG;
  - status panel counters: renders = tasks - disk hits, with disk hits counted
    separately; the loaded flags in renderer_status are set for kinds of tasks
    that actually occurred.
- `MdHeading` in the core got an `id` field, from which the adapter rebuilds the
  slug→id table for anchors.
- Verified:
  - `ctest -L MARKDOWN`: 38/38 passed (with markdown_view, export, render
    switches, status panel and md_viewer module tests);
  - local screenshots (`temp/render-style-demo`): formulas, Mermaid,
    highlighting, tables and outline are fine in light and dark;
  - the quickjs and core-only mdhtml builds still pass 8/8.

Known trade-offs:
- The old render_service/cache code stays in the adapter, still covered by
  tests, although `MarkdownView` no longer uses it; S6 cleans it up or moves it.
- The core generates the SVGs again for every ApplyDocument, and the disk cache
  only saves rasterizing; a content cache is left for a later core version.
- The per-lane numbers in the status panel come from the core's totals, so the
  three lanes cannot be told apart yet.

## S6 Parity and wrap-up (done)

- The SDK is now the core alone: the `Development` component installs only the
  static libraries `qlitemd_mdhtml`, md4c and tree-sitter (and qjs when
  selected), 9 public core headers and `qlitemdConfig.cmake`. The adapter and
  qlitehtml/litehtml are no longer installed.
- Rewrote `cmake/qlitemdConfig.cmake.in` without Qt: it only needs Threads and
  provides the imported target `qlitemd::mdhtml`. ratex/merman are still
  imported as optional native shared libraries; resvg is no longer part of the
  core SDK.
- `examples/minimal` is now a console program without Qt: it renders built-in or
  given Markdown, prints HTML, and writes all formula and Mermaid SVGs with
  `--assets <dir>`. It serves as the install/consumer smoke test.
- Adapter tests moved from `tests/markdown` to
  `examples/md_viewer/qt_adapter/tests`; paths in the top-level CMake and CI
  follow.
- Removed code from MarkdownView that the core replaced: `render_service_`,
  `OnTaskFinished`/`OnAllFinished`, `RegisterImage`/`DecodeCachedImage`,
  `pending_parse_`/`pending_rendered_`.
- The core-only CI job also installs, and builds and runs the minimal consumer;
  the Windows/Linux jobs still cover the adapter and md_viewer.
- Docs: README (Chinese and English), CLAUDE.md, docs/architecture.md,
  docs/rendering.md, CHANGELOG and the adapter readme updated to the new
  structure and SDK target; the design document is marked as implemented.

### Final verification

- Local Qt 5.15.2 x86 ratex+merman: MARKDOWN 38/38 (with adapter, MarkdownView,
  export, status panel and md_viewer modules).
- Local Qt 5.15.2 x86 quickjs: mdhtml 8/8.
- Fresh core-only build directory (no Qt, quickjs): 8/8.
- core-only installation → separate minimal consumer built, ran and wrote two
  SVG assets; the SDK tree has no Qt headers or libraries and no qlitehtml.
- Native SDK installation → separate minimal consumer ran.
- md_viewer screenshots in light and dark
  (`temp/render-style-demo/artifacts/style-light.png` / `style-dark.png`):
  formulas, Mermaid, code, tables and outline are fine.
- `clang-format --dry-run --Werror` passed for all C++ in the repository.

### Remaining trade-offs

- The core has no content cache across ApplyDocument calls; the disk cache only
  skips rasterizing.
- The C API is synchronous for now; async handles come with the Avalonia
  integration.
- Cancelling native merman/RaTeX has to wait for the current image; QuickJS can
  be interrupted.
- The adapter keeps the old renderer code for existing pure-function tests and
  diagnostics, but MarkdownView no longer uses it; it can be removed separately.
