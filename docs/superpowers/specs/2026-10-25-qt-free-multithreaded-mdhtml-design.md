# Design: a Qt-free, multithreaded Markdown → HTML pipeline

Date: 2026-10-25
Branch: `feature/qt-free-mdhtml`
Status: implemented (S1–S6, see the implementation log)

## Final decisions

Decided under the maintainer's authorization of 2026-10-25; the implementation
does not ask again for each of them:

1. **Full refactoring**: the Qt rendering layer of `src/markdown` is no longer
   part of the library. A new core without Qt, `qlitemd_mdhtml`, is added. The
   Qt adapter (MarkdownView, qlitehtml, SVG rasterizing, PNG cache, theme
   resources) moves as a whole to `examples/md_viewer/qt_adapter/` and is linked
   by md_viewer and the adapter tests. No compatibility library "qlitemd_markdown
   with Qt" remains.
2. **C interface**: the core is designed for a C ABI from the start. First comes
   `include/qlitemd/mdhtml_c.h` with synchronous rendering, access to results
   and assets, a font metrics callback and destroy functions, for P/Invoke from
   C#/Avalonia later. A C interface for async jobs follows once the core is
   stable.
3. **Public API**: C++17, UTF-8 `std::string`, no namespaces, types prefixed
   with `Md`, no Qt in public headers.
4. **Assets**: the HTML uses `qlitemd-asset:<id>` and the result carries an
   asset table; a helper for export inlines them as data URIs. Large SVGs are
   not put into the HTML directly.
5. **Engines**: tree-sitter and the SVG implementations of RaTeX/merman and
   QuickJS are built in by default. With `QLITEMD_MDHTML_BUILTIN_ENGINES=OFF`
   only parsing and assembly remain and the host injects engines through
   callbacks. The core does not link resvg/QtSvg.
6. **Font metrics**: `MdDefaultFontMetrics` by default (a deterministic
   approximation); the Qt adapter provides `QtMdFontMetrics`; the C interface
   takes a table of function pointers.
7. **SVG profile**: standard SVG by default. Post-processing for QtSvg stays in
   the Qt adapter, chosen by rasterizer backend, and is not on the core's
   default path.
8. **Tests**: add `tests/mdhtml` (GoogleTest, no Qt). The Qt tests in
   `tests/markdown` become adapter tests. `examples/minimal` becomes a console
   consumer without Qt that verifies the installed core SDK.
9. **Threads**: a coordinator and three std thread lanes for
   highlight/formula/mermaid; parsing and assembly are single-threaded;
   cancelling, progress and deterministic assembly are supported.
10. **Installation**: the SDK installs only core headers, static libraries and
    the package config `qlitemd::mdhtml`, not the Qt adapter. The md_viewer
    package still contains qlitehtml, linked statically into the example.

### Subtasks and commits

- S1 Core skeleton: `src/mdhtml`, std types, md4c parsing, HTML assembly,
  headings/code/outline, core tests; commit "core: Qt-free parsing and
  assembly".
- S2 Highlighting: tree-sitter and its queries ported to std; commit "core: port
  syntax highlighting".
- S3 SVG engines: RaTeX/QuickJS formulas, merman/QuickJS Mermaid, SVG size and
  colour, injected font metrics; commit "core: SVG output for formulas and
  Mermaid".
- S4 Scheduling and C API: thread pool, cancelling and progress, C ABI,
  core-only CI; commit "core: threaded scheduling and C API".
- S5 Moving the Qt adapter: MarkdownView/qlitehtml/cache/rasterizing/themes,
  connected to core assets; commit "refactor(md_viewer): move the Qt adapter".
- S6 Parity and wrap-up: md_viewer regression tests, moving tests,
  docs/installation/CI; commit "docs/test: finish the Qt-free refactoring".

An email is sent after each subtask and at the end; important trade-offs are
recorded in `docs/superpowers/notes/2026-10-25-mdhtml-refactor-log.md` along the
way.

## 1. Background

`src/markdown` currently keeps Markdown parsing, code highlighting, formulas,
Mermaid and qlitehtml layout in a single Qt module:

- `ParseMarkdown()` / `CollectRenderTasks()` / `AssembleMarkdown()` run on the
  GUI thread (`MarkdownView::StartRender` is posted by a `QTimer`); parsing and
  assembling a large document blocks the UI.
- The slow parts, highlighting, formulas and Mermaid, already run on background
  workers. But these use `QThread` + `QObject` signals and
  `QString`/`QByteArray`/`QColor`, so they cannot be reused without Qt.
- The final product of formulas and Mermaid is a `RenderedImage` (PNG); SVG is
  only an intermediate that resvg/QtSvg rasterizes.
- Mermaid's text layout depends on `QFontMetricsF`/`QTextLayout`. merman's C
  callback also measures through Qt, and choosing the font family requires the
  GUI thread.
- qlitehtml only takes `QPixmap`, so the display layer has to turn SVG into
  bitmaps; that is no reason to tie the md→html core to it.

The goal is a separate C++17 library without Qt for "Markdown bytes → HTML + SVG
resources", in which parsing, block rendering and assembly can all run on
background threads. Qt is only left with rasterizing the SVG and displaying the
page in qlitehtml.

## 2. Goals and non-goals

### Goals

1. A new core library without Qt: public headers, implementation and tests
   include no Qt headers and link no Qt libraries.
2. The whole of `md -> html` can run asynchronously and in parallel: parsing in
   the background, highlighting/formulas/Mermaid in parallel per block, and
   deterministic assembly in source order.
3. For formulas and Mermaid the core produces only SVG; it creates no PNG and
   does not call resvg/QtSvg.
4. Text measurement can be injected: a deterministic approximation by default,
   real font metrics from the host (Qt adapter, FreeType and so on).
5. The public API of `MarkdownView` stays the same. The Qt adapter connects
   HTML + SVG to qlitehtml and changes behavior, export, cache and status panel
   as little as possible.

### Non-goals

- HTML layout, scrolling, selection, clipboard or windows in the core.
- Deciding theme CSS in the core; the host still provides it.
- Changing the Markdown dialect (still md4c's GFM).
- Replacing qlitehtml with a browser engine.
- Rendering across processes or machines in the first stage.

## 3. Architecture

```text
Caller (Qt MarkdownView / other hosts)
        │  RenderAsync(markdown, options)
        ▼
┌─────────────────────────────────────────────────────────────┐
│ qlitemd_mdhtml (plain C++17, no Qt)                         │
│                                                             │
│  coordinator thread                                         │
│    parse (md4c) → collect tasks → assemble HTML             │
│         │                  │                                │
│         │                  ├─ highlight lane (tree-sitter)  │
│         │                  ├─ formula lane (ratex/quickjs)  │
│         │                  └─ mermaid lane (merman/quickjs) │
│         ▼                                                   │
│  MdHtmlResult { html, assets(svg), outline, stats }         │
└─────────────────────────────────────────────────────────────┘
        │  callback / future
        ▼
Qt adapter
  SVG → QPixmap (resvg / QtSvg, as needed)
  HTML + image resources → QLiteHtmlWidget
  existing persistent PNG cache / status panel / export
```

Layers:

| Layer | Target | Qt | Responsibility |
|---|---|---|---|
| Core | `qlitemd_mdhtml` | no | parsing, task collection, scheduling, assembly, SVG assets |
| Engines | `qlitemd_mdhtml_engines` | no | SVG implementations of tree-sitter, RaTeX, merman, QuickJS |
| Qt adapter | `qlitemd_markdown` | yes | MarkdownView, litehtml, rasterizing, cache, theme resources |
| Example | `md_viewer` | yes | window, panels, interaction |

Engines are a separate target so that hosts that only want Markdown→HTML can do
without RaTeX/merman/QuickJS; the core itself needs only md4c and the standard
library.

### Alternatives

- **Only move ParseMarkdown/AssembleMarkdown to a QThread**: the smallest
  change, but public and internal types stay Qt and the binary still depends on
  it, so other hosts cannot use it.
- **Hide Qt behind a pimpl**: callers write no Qt but still have to link it,
  which is not "no Qt dependency".
- **New core + Qt adapter (this design)**: the core is pure std/C and Qt only
  displays. It costs porting work and a parity risk but has the cleanest
  boundary.

### Granularity

md4c parsing and the final HTML assembly stay single-threaded. Parsing is a
sequential single-pass state machine, and link reference definitions, HTML
blocks and placeholder order all depend on context; parsing pieces of the source
in parallel would change the meaning. The real gain comes from independent
blocks: code highlighting, formulas and Mermaid, which the current async service
has already shown to work in parallel. If parallel parsing is ever needed,
top-level blocks could be split and reference definitions handled separately, but
that is outside the first stage.

## 4. Draft of the public API

Following the repository's rule of not using namespaces, types have the `Md`
prefix.

```cpp
struct MdColor {
  uint8_t r = 0;
  uint8_t g = 0;
  uint8_t b = 0;
  uint8_t a = 255;
};

enum class MdTheme { Light, Dark };
enum class MdAssetKind { Formula, Mermaid };
enum class MdSvgProfile {
  kPortable,  // standard SVG for resvg and browsers
  kQtSvg,     // plus QtSvg post-processing (optional)
};

struct MdFontSpec {
  std::string family;   // resolved family; empty = provider default
  double size_px = 16.0;
  int weight = 400;
  bool italic = false;
};

struct MdTextMetrics {
  double width = 0.0;
  double ascent = 0.0;
  double descent = 0.0;
  int line_count = 1;
};

// Injected by the host; must be thread-safe, since workers may call it
// at the same time
class MdFontMetrics {
 public:
  virtual ~MdFontMetrics() = default;
  virtual std::string ResolveFamily(std::string_view css_list) const = 0;
  virtual MdTextMetrics Measure(std::string_view text,
                                const MdFontSpec& font) const = 0;
};

struct MdSvg {
  std::string svg;   // complete <svg>...</svg>, UTF-8
  int width = 0;     // intrinsic / viewBox size (CSS px)
  int height = 0;
};

struct MdAsset {
  std::string id;            // stable hash; qlitemd-asset:<id> in the HTML
  MdAssetKind kind;
  std::string source;        // TeX or Mermaid source
  MdSvg svg;
  bool display = false;      // display formula
};

struct MdHeading {
  int level = 0;
  std::string text;
  std::string anchor;
};

struct MdCodeBlock {
  std::string id;
  std::string language;
  std::string code;
};

struct MdRenderOptions {
  MdTheme theme = MdTheme::Light;
  MdColor formula_color{};
  bool formula = true;
  bool mermaid = true;
  bool code_line_numbers = false;
  MdSvgProfile svg_profile = MdSvgProfile::kPortable;
  std::shared_ptr<const MdFontMetrics> font_metrics;  // empty = default approximation
  std::size_t highlight_workers = 2;
  std::size_t formula_workers = 2;
  std::size_t mermaid_workers = 4;
};

struct MdRenderStats {
  int source_chars = 0;
  int html_chars = 0;
  int headings = 0;
  int code_blocks = 0;
  int formulas = 0;
  int mermaid_blocks = 0;
  int asset_count = 0;
  int worker_tasks = 0;
  int worker_failures = 0;
  int64_t parse_ms = 0;
  int64_t collect_ms = 0;
  int64_t worker_ms = 0;
  int64_t assemble_ms = 0;
};

struct MdHtmlResult {
  bool ok = false;
  std::string error;          // parse/fatal error; empty = success
  std::string html;           // body HTML without the html/style shell
  std::vector<MdAsset> assets;
  std::vector<MdHeading> outline;
  std::vector<MdCodeBlock> code_blocks;
  MdRenderStats stats;
};

class MdRenderJob {
 public:
  virtual ~MdRenderJob() = default;
  virtual void Cancel() = 0;
  virtual bool IsFinished() const = 0;
  // Blocks until done; need not be called from the GUI thread
  virtual MdHtmlResult Wait() = 0;
};

using MdProgressCallback = std::function<void(int completed, int total,
                                              int in_flight)>;

class MdHtmlPipeline {
 public:
  explicit MdHtmlPipeline(const MdPipelineOptions& options = {});
  ~MdHtmlPipeline();

  // Parsing, block rendering and assembly run on internal threads;
  // callbacks run on the coordinator thread
  std::shared_ptr<MdRenderJob> RenderAsync(
      std::string markdown, MdRenderOptions options,
      MdProgressCallback progress = {});
  // Synchronous shortcut: waits inside but still uses the thread pool
  MdHtmlResult Render(std::string markdown, MdRenderOptions options = {});

  void CancelAll();
  MdServiceStatus Status() const;  // plain C++ struct, mapped by the Qt adapter
};
```

### Injecting engines

`qlitemd_mdhtml_engines` provides the default engines; the host can replace them:

```cpp
struct MdBackends {
  std::function<std::optional<std::string>(
      std::string_view code, std::string_view language)> highlight;
  std::function<std::optional<MdSvg>(
      std::string_view tex, bool display, MdColor color)> formula;
  std::function<std::optional<MdSvg>(
      std::string_view code, MdTheme theme)> mermaid;
};
```

An empty function turns its stage off, and the source text or code block is
shown instead. The core can thus be tested alone and connected to other engines.

## 5. HTML and resource contract

- `html` is UTF-8 body HTML without an `<html>`/`<style>` shell; the host still
  adds the CSS.
- Formula and Mermaid output:

  ```html
  <img src="qlitemd-asset:<id>" class="math-display" width="320" height="48">
  <img src="qlitemd-asset:<id>" class="mermaid" width="960" height="540">
  ```

  `width`/`height` are the SVG's intrinsic size. The host's resource handler
  gets `MdAsset.svg` by `<id>`. The HTML carries no large base64 strings, and
  qlitehtml does not have to understand inline SVG.
- Export: `MdHtmlResult::InlineAssets()` (a planned helper) replaces the `<img>`
  sources with `data:image/svg+xml;base64,...`, without the host's resource
  table.
- Failed formulas and diagrams fall back as before to `<code class="math-src">`
  or a highlighted code block; there is no empty `MdAsset`.
- Copy links, heading `id`/`data-md-slug`, outline and the code block table keep
  their meaning. The HTML stays byte-identical to the current `AssembleMarkdown`
  where possible, for parity tests.

## 6. Threads

### 6.1 Threads

- One coordinator thread parses (md4c), collects tasks, waits for results and
  assembles. Parsing and assembly no longer use the GUI thread.
- Three task lanes, with the numbers that work today as defaults:
  - highlight: tree-sitter, light on CPU, many tasks;
  - formula: RaTeX/QuickJS, heavy tasks;
  - mermaid: merman/QuickJS, the heaviest tasks, 4 workers by default.
- Every worker has its own engine state (`TSParser`, QuickJS runtime, merman
  handle); these objects cannot be shared between threads.
- On Windows QuickJS needs a larger native stack (32 MB today). The core wraps
  thread creation with `_beginthreadex`/pthread attributes, since the default
  `std::thread` stack is too small. POSIX uses `pthread_attr_setstacksize`.

### 6.2 Tasks and determinism

1. Parsing produces placeholders and the block list in source order.
2. Tasks are deduplicated by a stable key:
   - highlight: `(code, language)`
   - formula: `(trim(tex), display, color)`
   - mermaid: `(code, theme)`
3. The result table is indexed by `(kind, key)`; each key is rendered once.
4. Assembly looks results up in source order; the order in which workers finish
   does not affect the HTML.
5. An asset `id` is the SHA-256 prefix of kind + key. It is stable across
   processes, which also helps the host's persistent cache.

### 6.3 Cancelling and progress

- Each job has a `std::atomic<bool> cancel`. Queued tasks are dropped when
  dequeued, running ones check at block boundaries, and QuickJS is stopped
  through its interrupt handler.
- Results carry a generation id; outdated ones are not assembled.
- The coordinator reports progress as `(completed, total, in_flight)`; the Qt
  adapter posts it to the GUI thread with `QMetaObject::invokeMethod`.
- A cancelled job does not call the success callback; `Wait()` returns an empty
  result with a cancelled flag.

### 6.4 Thread counts and back-pressure

- `MdRenderOptions` can override the worker count of each lane. The default is
  today's 2/2/4, limited by `hardware_concurrency`.
- Queues are bounded. When one is full, `RenderAsync` returns a back-pressure
  error or blocks the submitting thread (planned: one bounded queue per
  pipeline, capacity 256 by default; the Qt adapter only ever has one active job
  and will not fill it).
- One shared pipeline per process, or one per document? Suggestion: the core
  offers a configurable shared pool, and the Qt adapter keeps its process-wide
  singleton so that tabs and views share it.

## 7. Font metrics

### 7.1 Interface

`MdFontMetrics` is the injection point. It must:

- be `const` and thread-safe;
- resolve CSS font families in `ResolveFamily(css_list)`;
- return width, ascent and descent from `Measure(text, font)`, and `line_count`
  when wrapping is needed (or offer an optional `MeasureWrapped`).

### 7.2 Default implementation

`MdDefaultFontMetrics`:

- reads no system fonts and does not depend on Qt/FreeType;
- estimates Latin by average width, CJK/full-width as 1em, and combining
  characters and emoji conservatively as 1em;
- uses `sans-serif` as the family, taking the first known generic family from a
  CSS list;
- gives the same output on every platform, which suits servers and tests without
  fonts.

It only guarantees valid SVG with text that does not overflow much, not a
pixel-exact match with the host's fonts. The size of Mermaid nodes follows the
metrics, so production hosts should inject real ones.

### 7.3 Qt adapter

`QtMdFontMetrics` lives in `qlitemd_markdown` (the Qt layer):

- `ResolveFamily` chooses the CJK family with `QFontDatabase` on the GUI thread
  and caches it;
- `Measure` creates `QFontMetricsF`/`QTextLayout` on the calling thread;
- candidate order and fallback stay as in `MermaidFontFamily`;
- workers thus need no GUI-thread objects, and no Qt types enter the core.

A FreeType/HarfBuzz provider could be added later but is not part of this round.

## 8. SVG contract

### 8.1 The core only produces SVG

- Formulas: `ratex_render_svg` from RaTeX, or the `<svg>` extracted from
  QuickJS MathJax's `<mjx-container>`; inject the foreground colour and parse
  width/height/viewBox.
- Mermaid: SVG from merman's `render`, or `r.svg` from QuickJS mermaid; extract
  the root element. The theme is set through mermaid's init directive.
- The core creates no `QImage`/`QPixmap`, does not call resvg/QtSvg and does no
  2x sampling.

### 8.2 SVG profile

- `kPortable`: only extracts the root element, removes the XML declaration and
  injects the formula fill; for resvg, browsers and other hosts.
- `kQtSvg`: `kPortable` plus the existing QtSvg post-processing (backgrounds
  without a size, `stroke-dasharray="0"`, baking tspan positions, CSS inlining,
  marker expansion, forced font family). This code is now in
  `mermaid_svg_cleanup.cpp` and could:
  1. stay in the Qt adapter and be used only with the QtSvg backend; or
  2. be ported to plain C++ step by step as an optional profile of the core.
- Recommendation: start with 1, so QtSvg compatibility does not complicate the
  core's SVG code. Do 2 if other hosts need QtSvg.

Note: the top-level CMake requires resvg with `merman` because the display
pipeline rasterizes merman's SVG with it. The new core only produces SVG and
does not need resvg; the Qt adapter then chooses resvg or QtSvg. The restriction
stays in the Qt/display target only, and the core's merman backend can be used
alone.

### 8.3 Size and failures

- The intrinsic size is parsed from `width`/`height` and `viewBox` in plain C++.
  An SVG without a valid size counts as failed and falls back to the source or
  code block.
- SVG strings are limited (8 MiB per asset, for example), so abnormal input
  cannot use up the memory; larger ones count as failed and are logged in the
  diagnostics.

## 9. Mapping of the existing code

| Existing | What happens |
|---|---|
| `markdown_to_html.cpp` / `heading_ids` / `html_escape` | Moves to `std::string`/`string_view`; same algorithm and output |
| `code_highlighter` / `tree_sitter_highlighter` | Moves to std types; tree-sitter queries become C strings/byte arrays generated at build time instead of qrc |
| `formula_renderer` | SVG generation is split out, without `RenderedImage`/rasterizer; two paths, RaTeX and QuickJS |
| `mermaid_renderer` / `merman_renderer` | SVG generation is split out; merman's measurement callback uses `MdFontMetrics`; the QuickJS bridge uses std and hand-written JSON |
| `js_runtime` | Moves to std types and `std::chrono`, without `QString`/`QByteArray`/`QElapsedTimer` |
| `mermaid_svg_cleanup` | Stays in the Qt adapter by default; ported as a profile if needed |
| `svg_rasterizer` | Stays entirely in the Qt adapter; the core does not link resvg/QtSvg |
| `markdown_render_context` / `render_cache` / `render_service` | The core gets C++ caching and scheduling; the Qt adapter keeps the persistent PNG cache and status mapping |
| `markdown_theme` | The core uses `MdTheme`/`MdColor`; the Qt layer maps enums and colours |
| `markdown_view` | Keeps its public API; uses core jobs inside and rasterizes SVG in the Qt layer |

### Cache

- Core: in-memory result table and deduplication, living as long as the job; LRU
  optional.
- Qt adapter: keeps the persistent PNG cache, keyed by asset id + output scale.
  The pipeline version is raised with the upgrade, which invalidates old
  entries.
- A persistent SVG cache that other hosts could use may follow later, not in
  this round.

## 10. CMake and directories

Proposed additions:

```text
src/mdhtml/
  md_html_pipeline.h/.cpp
  md_parser.h/.cpp          // md4c + formula extraction
  md_assembler.h/.cpp       // fills in code blocks/formulas/headings
  md_asset.h/.cpp           // SVG extraction, size, colour
  md_font_metrics.h/.cpp    // interface + default approximation
  md_thread_pool.h/.cpp     // std::thread / platform stack wrapper
  md_engine_state.h/.cpp
  md_backends.h
  engines/
    md_tree_sitter.cpp
    md_ratex.cpp / md_quickjs_formula.cpp
    md_merman.cpp / md_quickjs_mermaid.cpp
tests/mdhtml/               // GoogleTest, no Qt
examples/minimal_core/       // console consumer without Qt (optional)
```

CMake:

- `QLITEMD_BUILD_CORE` (default ON): builds `qlitemd_mdhtml`.
- `QLITEMD_CORE_ONLY` (default OFF): does not look for Qt or build qlitehtml /
  FluentUI / md_viewer; only the core, engines and core tests.
- `qlitemd_markdown` links `qlitemd_mdhtml` as PRIVATE; the public header of
  `MarkdownView` still exposes no core types (or does so gradually).
- Installation: core headers in `include/qlitemd/mdhtml/`, archives in `lib`;
  `qlitemdConfig.cmake` provides the target `qlitemd::mdhtml`.
- Public headers must not include Qt; core targets must not link any Qt target.

## 11. Qt adapter and migration steps

1. The core first exists beside the Qt pipeline, and `MarkdownView` chooses old
   or new by a switch.
2. The new adapter:
   - calls `MdHtmlPipeline::RenderAsync` and marshals the callback to the GUI
     thread;
   - turns every `MdAsset.svg` of an `MdHtmlResult` into 1x/2x QPixmaps with
     `RasterizeSvg` (resvg or QtSvg, as configured);
   - hands them to qlitehtml through the existing `RegisterImage`/`mj:` tokens;
   - reuses `code_blocks`, `heading_ids`, `outline` and the status panel.
3. With the old path off, run the 30 existing tests and the new core tests, and
   compare the HTML output.
4. Move the persistent cache and export:
   - HTML export uses `InlineAssets()`;
   - PDF is still laid out for print media by qlitehtml;
   - PNG cache keys include the pipeline version.
5. Finally remove the old `ParseMarkdown`/`AssembleMarkdown`/Qt workers, or keep
   them as compatibility wrappers.

## 12. Tests and CI

### Core tests (no Qt)

- HTML parity: tables, task lists, strikethrough, code blocks, heading slugs,
  formula extraction, mermaid fences, escaping, CJK/emoji; golden comparison
  with the current output.
- SVG: root element, intrinsic size, formula colour, no PNG, stable ids,
  fallback on failure.
- Threads: fake backends with different delays check stable output order,
  deduplication, cancelling, progress and back-pressure; TSAN/ASAN optional.
- Font metrics: a fake provider changes the size of Mermaid diagrams; the
  default provider is deterministic.
- No Qt: the `QLITEMD_CORE_ONLY` configuration does not look for Qt; CI checks
  that `ldd`/`dumpbin` of the core targets shows no Qt.

### CI

- New `core-only` job: Ubuntu 24.04 without Qt builds the core and runs its
  tests; the same on Windows x64.
- Existing Qt tests keep running; parity tests are added.
- The arm64 Focal job could run only the core to save QEMU time.
- Benchmark: a document mixing formulas, Mermaid and code blocks, with serial
  and parallel times recorded.

## 13. Performance acceptance

- For a document with 100 formulas, 20 Mermaid diagrams and 200 code blocks on 4
  cores, the parallel total is ≤ 60% of the serial one (at least 1.7x); the
  benchmark decides the exact numbers.
- Parsing + assembly gets no more than 10% slower from the port.
- md4c parsing and the final assembly no longer run on the GUI thread; parsing
  does not block the first screen of a large document.
- Cancelling takes ≤ 100 ms, not counting a QuickJS block in progress (QuickJS
  can be interrupted).
- Peak memory is no higher than with the current PNG pipeline; SVG strings are
  limited to 8 MiB per asset.

## 14. Risks

1. **Large port**: `markdown_to_html`, `mermaid_svg_cleanup` and the renderers
   use Qt heavily. Work in stages with parity tests, not in one rewrite.
2. **Font metrics differ**: with the default approximation, Mermaid nodes have
   other sizes than with Qt; only real metrics from the host match exactly. Docs
   and API must say so clearly.
3. **QtSvg compatibility**: the core outputs standard SVG, and QtSvg needs the
   existing cleanup. Keep it in the Qt layer and QSvg's limits out of the core.
4. **Thread safety**: QuickJS/merman/RaTeX instances cannot be shared. One per
   worker, with strict pipeline lifetime and job cancelling.
5. **Windows stack**: QuickJS needs a 32 MB native stack; `std::thread`'s
   default is not enough and needs a platform wrapper.
6. **Cache invalidation**: changed asset ids and PNG cache keys make old entries
   miss; invalidate them all at once through the pipeline version.
7. **Public API/installation**: core headers must not contain Qt; installing
   `qlitemd::mdhtml` and its package config needs a new component and docs.
8. **Build matrix**: the core has to build on Linux/Windows without Qt; QuickJS
   bytecode, tree-sitter queries and font metrics all have to be portable.

## 15. Stages and effort (rough estimate)

| Stage | Content | Estimate |
|---|---|---|
| 0 | List Qt uses, create the core target, CI skeleton without Qt | 0.5 days |
| 1 | md4c parsing + assembly + headings/code/outline in std | 2 days |
| 2 | tree-sitter highlighting in std + embedded queries | 1 day |
| 3 | Formula/Mermaid SVG + default font metrics + injection interface | 4 days |
| 4 | std thread pool, cancelling, progress, deterministic assembly | 2 days |
| 5 | Qt adapter (SVG→QPixmap, cache, export, status) | 4 days |
| 6 | parity/benchmark/docs/CI | 2 days |
| Total | | about 15.5 person-days |

## 16. Decisions to confirm

1. Publish the core as an SDK (`qlitemd::mdhtml`) or use it internally first?
   Suggestion: internal target first, installed and public once parity is
   stable.
2. Assets as `qlitemd-asset:<id>` + table (recommended) or inline `<svg>`?
   Inline makes the HTML very large, and qlitehtml may not support it.
3. Is highlighting part of the core? Suggestion: yes; tree-sitter has no Qt
   already, and porting is manageable.
4. Default font metrics: "deterministic approximation + injection", or a
   built-in table of real metrics/FreeType? Suggestion: the former, with the
   latter as an optional provider.
5. QtSvg compatibility in the Qt adapter (recommended, no core profile for now)
   or as a `kQtSvg` profile of the core?
6. Keep 2/2/4 as default thread counts? May the host adjust them to the size of
   the document?
7. Keep the old free function `MarkdownToHtml` as a compatibility wrapper?
   Suggestion: until the next major version.
8. Does the Qt layer keep managing the persistent cache, or does the core offer
   an SVG disk cache interface?

## 17. Conclusion

This split separates producing content from displaying it with Qt. The core
depends only on C/C++ libraries and outputs HTML + SVG; the Qt layer remains
responsible for qlitehtml, rasterizing, cache and interaction. The gain from
threads comes mostly from rendering formulas, Mermaid and highlighting in
parallel per block, and from moving parsing and assembly off the GUI thread. A
core without Qt also leaves room for other hosts, pre-rendering on servers and
new platforms such as arm64.
