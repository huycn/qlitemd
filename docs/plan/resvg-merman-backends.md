# Integrating the resvg and merman render backends

Status: integrated and tested on Windows with Qt 5.15.2 x86/x64 and Qt 6.8.3
x64; Linux not verified.
Date: 2026-10-22.
Branch: `rs-backend-svg` (renamed from `feat/resvg-renderer`).
Experiments:

- `temp/mermaid-pk/`: side-by-side comparison of QuickJS + mermaid.js with
  QtSvg and resvg;
- `temp/resvg-vs-qtsvg/`: minimal integration of the static resvg library;
- `temp/merman-ffi-demo/`: x64 demo of merman-ffi + resvg, with conclusions;
- `temp/cmake-cargo-check/`: calling `cargo build` from CMake at build time.

## Decisions

- **Diagram types**: an explicit list, not `all-diagrams`.
- **Math**: formulas inside Mermaid diagrams are out of scope, so `math` is not
  built; formulas stay with MathJax.
- **QuickJS**: stays. MathJax and highlight.js keep using it; highlighting is
  not a bottleneck.
- **Platforms**: only x86/x64 with Qt 5.15.2 + MSVC2019 is verified this time;
  WSL/Linux and Qt 6 are left out for now.
- **Distribution**: merman is vendored like resvg, as prebuilt DLLs and headers;
  the default build does not call cargo.

## 1. Purpose

Formulas and Mermaid diagrams in `MarkdownView` are both rasterized by
`QSvgRenderer` (the QtSvg module). Two kinds of problems have persisted in
production:

- Mermaid diagrams with wrong fill colours, low text contrast and missing
  elements;
- nearly a thousand lines of post-processing in `mermaid_svg_cleanup.cpp` (text
  positions, CSS inlining, marker expansion) and the `currentColor` replacement
  hack in `formula_renderer`, all to work around QtSvg, at a constant
  maintenance cost.

This plan contains two replacements. Each can be done alone, but they pay off
most together:

1. **Rasterizer**: `QSvgRenderer` -> resvg;
2. **Mermaid generator**: QuickJS + mermaid.js -> merman-ffi.

merman's `resvg-safe` output is made for resvg. With merman alone, QtSvg would
still not understand CSS class selectors, most of `mermaid_svg_cleanup` would
have to stay, and only speed would be gained. Both should therefore be evaluated
as one migration.

## 2. Current state

The pipeline today:

```text
Markdown
  -> mermaid.js (QuickJS bytecode + dom_shim + path_bbox)
  -> raw SVG
  -> mermaid_svg_cleanup (CSS inlining, marker expansion, text positions)
  -> QSvgRenderer
  -> QImage / PNG data URI

Markdown formulas
  -> MathJax (QuickJS bytecode)
  -> SVG
  -> currentColor replacement in formula_renderer
  -> QSvgRenderer
```

Key facts:

- QuickJS serves Mermaid, MathJax and code highlighting. merman only replaces
  the generation of Mermaid diagrams, so **QuickJS cannot be removed because of
  it**. Formulas and highlighting still need the `md_mj` and `md_hl` payloads.
- Mermaid's SVG relies heavily on `<style>` and class selectors, which QtSvg
  does not support. This is the root cause of the quality problems, and
  post-processing cannot fully solve it.
- The text positioning in `mermaid_svg_cleanup` makes up for QtSvg's handling of
  tspans. After moving to resvg, remove such steps one by one based on diffs,
  not the whole file at once.

## 3. Evaluation of resvg

### 3.1 Quality

The same mermaid SVG given to QtSvg and to resvg:

- Sequence diagram: QtSvg fills participant boxes wrongly, has low text contrast
  and falls back to a serif font; resvg gets everything right.
- Class diagram: QtSvg loses class names, stereotypes and multiplicities, and
  the layout collapses; resvg reproduces it completely.
- Root cause: QtSvg supports neither `<style>` blocks nor CSS class selectors,
  while mermaid sets most fills, text colours and font families through CSS.
- Formulas: comparable quality. resvg supports `currentColor` natively, so the
  replacement hack in `formula_renderer` can go.
- x86 and x64 lead to the same conclusion; both
  `3rdparty/resvg/bin/{x64,x86}/resvg.dll` were verified to load.

The evidence is in `docs/plan/resvg-vs-qtsvg/`.

### 3.2 Performance

The evaluation program was not optimized, so absolute numbers are only good for
comparison. Rasterizing large diagrams takes about as long on both sides. For
small formulas, the resvg numbers include creating `resvg_options` and scanning
the system fonts every time; a real integration must reuse the options:

| Diagram | QtSvg | resvg | Bitmap |
| --- | ---: | ---: | --- |
| sequence @2x | 166-190 ms | 211-237 ms | 2110x2046 |
| class @2x | 281-310 ms | 223-240 ms | 2849x1146 |
| formula @4x | 4-22 ms | 81-116 ms (with one-time costs) | small |

Conclusion: resvg improves quality and maintenance cost, not speed. With the
options reused properly it does not make things slower.

## 4. Evaluation of merman-ffi

Environment: Windows 11, VS2019 x64, Qt 5.15.2 x64, merman 0.9.2, resvg 0.48.1.
merman was built with:

```bash
cargo build -p merman-ffi --release --locked \
  --no-default-features \
  --features svg,diagram-flowchart,diagram-sequence,diagram-class,\
diagram-state,diagram-er,diagram-gantt,diagram-pie,diagram-journey,\
diagram-git-graph,diagram-mindmap,diagram-timeline,\
diagram-quadrant-chart,diagram-requirement
```

### 4.1 Four conditions that must all hold

1. **Enable the feature of each diagram type.** With `svg` alone, sequence and
   class diagrams return `status=5 Unsupported diagram type`. Production uses a
   fixed explicit list (sections 8 and 10), not `all-diagrams`.
2. **Use the `resvg-safe` pipeline.** The default `parity` output puts class
   diagram labels in `<foreignObject>`, which resvg does not know, so all text
   disappears. Request options:
   `{"svg":{"diagram_id":"...","pipeline":"resvg-safe"}}`.
3. **Provide text measurement from the host.** merman's deterministic metrics do
   not match Windows fonts: title boxes in class diagrams come out 12%-22% too
   narrow and the text is cut off at both ends. The `text_measure` callback has
   to be implemented with `QFontMetricsF`. It needs a `QGuiApplication`; with a
   `QCoreApplication` it crashes with an access violation.
4. **Use the same font for layout and SVG.** The class layout measures with
   Trebuchet MS by default, while the root CSS of the SVG may say
   `"Recursive Variable",arial`. Set `fontFamily` and
   `themeVariables.fontFamily` in `site_config` to the same family. `fontFamily`
   must not be at the root of the options, or merman refuses them with
   `status=3`.

### 4.2 Quality

With `theme:default`, `look:classic` and one font:

- Sequence diagram: participants, autonumber, loop/alt, activation bars, notes,
  messages across lifelines and Chinese text are all correct.
- Class diagram: stereotypes, generics, static members, relation labels,
  multiplicity `2..8` and notes are all correct, and titles are no longer cut
  off.
- Colours match the default theme of the current mermaid.js 11.16.

### 4.3 Performance

Same `.mmd`, same machine, Qt 5.15.2 x64, both RelWithDebInfo. Only Mermaid
source to SVG is measured, without resvg rasterizing. merman: median of 3 runs
after warm-up; mermaid.js: median of 3 runs:

| Stage | merman-ffi | QuickJS + mermaid.js | Factor |
| --- | ---: | ---: | ---: |
| engine setup | 7 ms | 138-299 ms | about 20 |
| sequence, first | 728 ms | 888 ms | 1.2 |
| sequence, warm | 11-13 ms | 562-604 ms | about 45-50 |
| class, first | 48 ms | 8.9 s | about 185 |
| class, warm | 26-28 ms | 8.4-8.7 s | about 300 |

merman's 728 ms is a one-time setup for the first diagram; every later one in
the process takes 11-28 ms. Rasterizing takes about as long for both. The class
bitmaps differ in size (merman 2892x1180, mermaid 4806x1036), so these numbers
say nothing about resvg itself. Generating plus rasterizing is roughly 180 ms
against 730 ms for sequence and 166 ms against 8.9 s for class.

## 5. Costs and limits

- Both resvg and merman are **distributed as prebuilt binaries**: the repository
  holds DLLs and headers, and development, CI and end users need no Rust.
- To upgrade, the maintainer needs Rust stable and the MSVC components. For
  resvg see `docs/guide/building-resvg.md`. merman has its own maintainer guide,
  `docs/guide/building-merman.md`, and is not part of the default CMake build.
- merman 0.9.2 follows Mermaid 12.1.0, while qlitemd currently bundles 11.16.0.
  Syntax, default theme and layout may all differ, so regression tests with real
  documents are needed.
- merman's `resvg-safe` can only fall back to plain-text labels; labels that
  depend on rich HTML/CSS lose their style. qlitemd avoids most of this with
  `htmlLabels:false`, but each diagram type still has to be checked.
- merman itself is Apache-2.0 OR MIT. Without `math` and `layout-elk`, no OFL
  font data and no EPL-2.0 ELK come in. `THIRD_PARTY_NOTICES.md` still has to be
  taken into account before distribution.
- This plan does not remove MathJax's need for JS. QuickJS stays, and MathJax
  and highlight.js do not change. Getting rid of JS entirely would need a
  separate plan for a formula renderer.
- Only x86/x64 with Qt 5.15.2 + MSVC2019 is covered. Building and font fallback
  on WSL/Linux and Qt 6 are not part of this acceptance.

## 6. Target architecture

```text
Markdown
  -> MermaidBackend
       legacy: QuickJS + mermaid.js + dom_shim + path_bbox
       native: merman-ffi (resvg-safe)
  -> SVG
  -> SvgRasterizer
       legacy: QSvgRenderer
       native: resvg
  -> QImage / PNG data URI

Markdown formulas
  -> MathJax (QuickJS)
  -> SvgRasterizer
```

Interfaces:

- `MermaidBackend::Render(code, theme, diagnostics)`: Mermaid source in, SVG
  out. The cache key consists of backend version, font fingerprint, theme and
  source.
- `SvgRasterizer::Render(svg, scale, diagnostics)`: SVG in, `QImage` out.
  Handles reuse of the options, font families and error mapping.
- `MermaidToImgTag` and the formula `SvgToImgTag` stay as facades over these
  interfaces; the protocol towards callers (`MarkdownRenderService`, cache,
  diagnostics) does not change.
- Switches select both backends. The defaults change only after verification,
  and the fallback stays for one version.

## 7. Integrating resvg

1. Add `src/markdown/resvg_renderer.{h,cpp}`, a thin wrapper around the C API:
   `resvg_options_create` -> `resvg_parse_tree_from_data` ->
   `resvg_get_image_size` -> `resvg_render` -> `QImage`. Reuse one
   `resvg_options` per thread or render context, so small formulas do not rescan
   the system fonts every time.
2. Switch `SvgToImgTag` in `formula_renderer.cpp` and `mermaid_renderer.cpp` to
   `SvgRasterizer`. Keep the QtSvg implementation for now and choose with
   `QLITEMD_SVG_BACKEND=resvg|qtsvg`.
3. CMake:
   - add the imported target `resvg::resvg`, choosing
     `3rdparty/resvg/bin/{x64,x86}/resvg.dll` and its import library by
     `CMAKE_SIZEOF_VOID_P`;
   - copy the DLL next to the executables;
   - `install(FILES ... DESTINATION bin COMPONENT Runtime)`;
   - list Apache-2.0 OR MIT in `NOTICE` and install `LICENSE-APACHE` and
     `LICENSE-MIT`.
4. Remove the `currentColor` replacement: resvg supports it natively. For the
   dark theme, `resvg_options_set_stylesheet` can inject `* { color: ... }`.
5. Handle `mermaid_svg_cleanup` step by step:
   - CSS inlining and marker expansion: diff the `MD_MARKDOWN_DUMP` output of
     the resvg backend in bulk, then remove;
   - text positions: keep for now, remove after comparing each diagram;
   - small fixes (rects without a size, `stroke-dasharray=0` and so on): verify
     one by one.
6. Verify: Qt 5.15.2 MSVC2019 x86/x64, the four sets of formula samples, offline
   fonts, `ctest -L MARKDOWN`.

## 8. Integrating merman-ffi

### 8.1 Files

Prebuilt binaries by default, no Rust needed:

```text
3rdparty/merman/
  include/merman.h
  include/merman_text_measurement_abi.h
  bin/x64/merman_ffi.dll
  bin/x64/merman_ffi.dll.lib
  bin/x86/merman_ffi.dll
  bin/x86/merman_ffi.dll.lib
  LICENSE-APACHE
  LICENSE-MIT
  THIRD_PARTY_NOTICES.md
  VERSION.md
```

`VERSION.md` records the merman version, Rust version, target, features and
SHA256 in the format of `3rdparty/resvg/VERSION.md`. CMake gets the imported
target `merman::ffi`, which picks the DLL and import library by architecture.
The DLL is copied next to the executables and installed with the `Runtime`
component.

### 8.2 Maintainer build

As with resvg, the default build **does not call cargo**. To upgrade merman, the
maintainer builds the x64/x86 DLLs as described in
`docs/guide/building-merman.md` and replaces the files in `3rdparty/merman`.
Section 9 keeps the results of calling cargo from CMake, but only as a proof
that it works, not as a way to build the product.

Build command (x64):

```bash
cargo build -p merman-ffi --release --locked \
  --target x86_64-pc-windows-msvc \
  --no-default-features \
  --features svg,diagram-flowchart,diagram-sequence,diagram-class,\
diagram-state,diagram-er,diagram-gantt,diagram-pie,diagram-journey,\
diagram-git-graph,diagram-mindmap,diagram-timeline,\
diagram-quadrant-chart,diagram-requirement
```

For x86 use `--target i686-pc-windows-msvc` in a `vcvars32.bat` environment.
merman's `rust-toolchain.toml` pins Rust 1.95.0; for x86 the
`i686-pc-windows-msvc` target has to be added to that toolchain.

### 8.3 C++ runtime wrapper

Add `src/markdown/merman_renderer.{h,cpp}`, implementing `MermaidBackend`:

1. ABI discovery: `merman_get_native_api`, checking ABI 3 and the layout digest.
2. One engine per worker. Concurrent calls to an engine with `text_measure`
   return `BUSY`; this matches the current model of one `JsRuntime` per worker.
   `MermanNativeEngineToken` must be `alignas(8)`: on x86 a local `uint64_t` is
   not guaranteed to be 8-byte aligned, and merman then returns
   `invalid-argument` with the message
   `out_engine must be aligned to 8 bytes`.
3. Fix font and theme through `site_config` in the engine options:
   ```json
   {
     "site_config": {
       "theme": "default",
       "look": "classic",
       "fontFamily": "<MermaidFontFamily()>",
       "themeVariables": { "fontFamily": "<MermaidFontFamily()>" }
     }
   }
   ```
   `fontFamily` must be the actual CJK family from `MermaidFontFamily()`, not
   the demo's Trebuchet, and resvg's sans-serif/serif fallback families must
   match it.
4. Request options:
   ```json
   {"svg":{"diagram_id":"...","pipeline":"resvg-safe"}}
   ```
5. Implement the `text_measure` callback with `QFontMetricsF`/`QTextLayout` for
   operations 6/7/8/11/15/16/18, which the demo verified. Return `handled=0` for
   others such as bbox extents and Y offset, and let real documents show whether
   they are needed.
6. Error mapping: `status=3` options, `4` no diagram, `5` parse error, `6`
   render error, `7` unsupported, `16` BUSY, each mapped to the existing
   `RenderDiagnostics` and to an error the user can see. Every result needs its
   `result_free`.
7. Add the merman version, feature list, font fingerprint, theme and the
   `resvg-safe` pipeline to the cache key, so an upgrade does not reuse old
   images.

### 8.4 What goes and what stays

- Remove the qjsc entries for `mermaid.js`, `dom_shim.js` and `path_bbox.js` and
  the QuickJS path in `mermaid_renderer.cpp`.
- Keep `md_mj` (MathJax) and `md_hl` (highlight.js).
- Keep `mermaid_svg_cleanup` on the merman + resvg path as a safety net for now,
  and remove steps one by one based on diffs, not the whole file.
- Keep using `js_runtime`, the thread model and the formula cache.

### 8.5 Diagram types and features

A fixed explicit list for the first version:

```text
svg
diagram-flowchart
diagram-sequence
diagram-class
diagram-state
diagram-er
diagram-gantt
diagram-pie
diagram-journey
diagram-git-graph
diagram-mindmap
diagram-timeline
diagram-quadrant-chart
diagram-requirement
```

- No `all-diagrams`. To add a type, change the feature list, rebuild the DLLs
  and update `VERSION.md`; the C++ code does not change.
- No `math`: formulas inside Mermaid diagrams are out of scope, and formulas
  stay with MathJax.
- No `layout-elk`/`layout-cytoscape`, to keep EPL-2.0 ELK out. Whether existing
  documents use the ELK layout has to be checked in stage 0.
- Not in the first version: architecture, block, C4, kanban, packet, radar,
  sankey, treemap, xychart, zenuml, swimlane and others; add them when needed.

## 9. Calling cargo build from CMake (proof only, not in the default build)

Tested in `temp/cmake-cargo-check/`:

- CMake 3.19+, Ninja;
- VS2019 `vcvars64.bat` environment;
- `find_program` with `HINTS "$ENV{USERPROFILE}/.cargo/bin"` finds
  `C:/Users/slamdd/.cargo/bin/cargo.exe` even when cargo is not in PATH;
- the custom target runs:
  ```text
  cargo build -p merman-ffi --release --locked \
    --no-default-features \
    --features svg,math,diagram-sequence,diagram-class
  ```
- an incremental build prints `Finished release profile ... in 1.89-3.13s`. This
  test used `svg,math,diagram-sequence,diagram-class` without `--target`, so the
  output was in `target/release/`; for the production features and the output
  path with `--target`, see 8.5 and 8.2.

Conclusion: **CMake can call cargo build**, under these conditions:

- On Windows it has to run in a vcvars/MSVC environment, or Rust cannot find
  `link.exe`.
- Use a custom target at build time, not the configure step.
- An empty target directory downloads and compiles every crate, which takes
  minutes; CI needs a cache or the prebuilt DLLs.
- For x86, the Rust 1.95.0 pinned by merman needs the `i686-pc-windows-msvc`
  target (`rustup target add ... --toolchain 1.95.0-x86_64-pc-windows-msvc`).
- The x86 DLL was loaded and used for rendering in a Qt 5.15.2 x86 demo; the
  production integration still has to be verified.
- Linux has other file names and library suffixes; not verified here, to be
  handled separately.

So CMake can call cargo, but this plan **does not use it**: merman is vendored
like resvg, and production builds only consume prebuilt DLLs. The Rust toolchain
thus does not become a hard dependency for every developer, and CI does not
download crates on every build.

## 10. Implementation plan

Fixed scope: x86/x64 with Qt 5.15.2 + MSVC2019; no Linux/WSL, no Qt 6, no
formulas inside Mermaid diagrams, no `all-diagrams`. Only prebuilt merman DLLs
are vendored, and the default build does not call cargo.

Progress: A, B and C are done; of D, the Windows installation, licenses, build
guide and x86/x64 tests are done. The old QuickJS/QSvgRenderer backends stay as
build switches and will be removed one version later, as planned. Linux/Qt 6 is
not part of this acceptance.

Results (2026-10-22):

- Qt 5.15.2 MSVC2019 x86/x64: `ctest -L MARKDOWN` 20/20 passed.
- `qtsvg + quickjs` x86: 20/20 passed.
- `resvg + quickjs` x86: 20/20 passed.
- `examples/minimal` built and ran against the installed SDK.
- `md_viewer` with `MD_MARKDOWN_DUMP` on the 13 listed diagram types: images in
  both the light and the dark theme.
- Qt 6.8.3 x64 built in a fresh directory and passed `ctest -L MARKDOWN`; the UI
  was not checked by hand.
- Linux not verified; Linux/WSL currently falls back to `qtsvg + quickjs`.

### 10.1 Stage A: vendor merman

| Task | Content | Acceptance |
| --- | --- | --- |
| A1 | Build x64/x86 DLLs with the features of 8.5; record SHA256 | dumpbin recognizes both; the x86 DLL loads in a Qt 5.15.2 x86 process |
| A2 | Create `3rdparty/merman/` with headers, DLLs, import libraries, licenses, `THIRD_PARTY_NOTICES.md` and `VERSION.md` | Same structure as resvg; `VERSION.md` states version, target and features |
| A3 | Add the imported target `merman::ffi`; choose the bin directory by pointer size; copy the DLL after the build | Configures and builds without Rust |
| A4 | Install the DLL with `Runtime` and the licenses with `Licenses`; add to `NOTICE` | Installation contains DLL and licenses |
| A5 | Write `docs/guide/building-merman.md`: Rust 1.95.0, x64/x86 commands, `rustup target`, checking the output | The maintainer can reproduce the DLLs from it |

### 10.2 Stage B: rasterize with resvg

| Task | Content | Acceptance |
| --- | --- | --- |
| B1 | Add the `SvgRasterizer` interface and `resvg_renderer.{h,cpp}`, covering reuse of the options, parse, size, render, QRgb | Unit test: a simple SVG gives a non-empty image of the right size |
| B2 | Use `SvgRasterizer` for `SvgToImgTag` in `formula_renderer.cpp` and `mermaid_renderer.cpp`; keep the QtSvg implementation | Backends can be switched; formulas and diagrams render |
| B3 | Add `resvg::resvg` to CMake; choose the DLL by architecture; copy to bin; install with `Runtime`; licenses | x64/x86 builds and packages contain `resvg.dll` |
| B4 | Reuse `resvg_options` per thread or context; same font families as `MermaidFontFamily()` | No repeated font scans for small formulas; correct Chinese fallback |
| B5 | Bulk diff with `MD_MARKDOWN_DUMP`; remove the `currentColor` replacement; remove cleanup steps based on the diff | No pixel regressions in formulas and diagrams; every removed step is recorded |

### 10.3 Stage C: generate with merman

| Task | Content | Acceptance |
| --- | --- | --- |
| C1 | Extract the `MermaidBackend` interface; turn the QuickJS implementation into a legacy adapter; keep `MermaidToImgTag` as a facade | Existing tests pass; cache key protocol unchanged |
| C2 | Add `merman_renderer.{h,cpp}`: ABI discovery, one engine per worker, `resvg-safe`, font and theme in `site_config`, error mapping | All listed types give SVG; error codes can be diagnosed |
| C3 | Implement `text_measure` for 6/7/8/11/15/16/18, verified by the demo; `handled=0` for the rest | Class titles not cut off; Chinese text measured correctly |
| C4 | Build switch `QLITEMD_MERMAID_BACKEND=quickjs|merman`, default quickjs; merman links `merman::ffi` | Both backends build; switching needs no code changes |
| C5 | Regression tests with documents: listed types, CJK, themes, cache, concurrency, diagnostics; compare SVG/PNG | No blocking differences in the listed types; performance recorded |
| C6 | Then make merman the default and keep QuickJS for one version | The default build no longer loads mermaid.js |

### 10.4 Stage D: clean up and release

| Task | Content | Acceptance |
| --- | --- | --- |
| D1 | Remove the qjsc entries of `mermaid.js`/`dom_shim.js`/`path_bbox.js`; keep `md_mj`/`md_hl` | These three are no longer compiled; formulas and highlighting work |
| D2 | Remove CSS, marker and text position steps from `mermaid_svg_cleanup` as recorded in B5 | Diffs back every removal; no regressions |
| D3 | Update README, NOTICE, package and licenses | Docs and package agree |
| D4 | Full verification: Qt 5.15.2 MSVC2019 x86/x64, `ctest -L MARKDOWN`, manual check of md_viewer | Merge into the main line once everything passes |

### 10.5 Dependencies and switches

```text
A (vendor the DLLs)
  -> B (rasterize with resvg)
  -> C (generate with merman)
  -> D (clean up and release)
```

- B only depends on A's directory and CMake structure and can overlap with C's
  interface design.
- C depends on B's `SvgRasterizer` and A's DLLs.
- The defaults change in two steps: to resvg after B, to merman after C.
- Keep the build switches `QLITEMD_SVG_BACKEND` and `QLITEMD_MERMAID_BACKEND`
  for at least one version.

### 10.6 Verification matrix

| Area | Scope |
| --- | --- |
| Platforms | Windows Qt 5.15.2 MSVC2019 x86/x64 |
| Diagrams | flowchart, sequence, class, state, ER, gantt, pie, journey, gitGraph, mindmap, timeline, quadrantChart, requirement |
| Formulas | inline, display, fractions, roots, Chinese `\text`, dark theme |
| Fonts | Chinese fonts, fallback for missing glyphs, offline |
| Cache | keys change after an upgrade, theme changes, repeated renders |
| Performance | one diagram warm, many in one document, warm-up at start |
| Diagnostics | parse error, no diagram, BUSY, missing DLL, freeing results |
| Tests | `ctest -L MARKDOWN`, new tests comparing the backends |

### 10.7 Rough estimate

- A: 0.5 days
- B: 1-1.5 days
- C: 2-3 days
- D: 1-2 days

About 5-7 working days in total. The main uncertainty is in C: how well the
documents cover the features and what text measurement still lacks, not the C
ABI itself.

## 11. Risks and open points

- **Version difference**: merman 0.9.2 follows Mermaid 12.1, we use 11.16.
  Changes in syntax and layout need a baseline of documents. The first version
  accepts different behavior within the listed types and promises nothing beyond
  them.
- **Diagram list**: do the 13 types in 8.5 cover your actual documents? If not,
  add the missing ones before stage A, to avoid rebuilding the DLLs repeatedly.
- **Text measurement**: the demo only verified 6/7/8/11/15/16/18; other diagram
  types may ask for bbox extents or Y offset. C3 has to fill these in from real
  documents, which is the main risk of stage C.
- **x86**: the DLL was built, and the demo rendered sequence and class diagrams
  with it. The engine token needs 8-byte alignment. To be verified again inside
  the qlitemd process.
- **Binary distribution**: `3rdparty/merman` holds only prebuilt DLLs and adds
  about 30 MB to the repository (16.7 MB x64 + 13.2 MB x86, with headers and
  licenses). Upgrades depend on the maintainer rebuilding them by the guide.
- **Fallback**: both QtSvg and QuickJS stay for one version. The switches are in
  10.5 and must be verified before the defaults change.
- **Licenses**: without `math` and `layout-elk` there is no OFL/EPL code. merman
  itself and its transitive dependencies still have to be listed according to
  `THIRD_PARTY_NOTICES.md`.
- **Appearance**: merman's `theme:default` + `look:classic` is close to mermaid
  11.16 but not pixel-identical; confirm that this is acceptable before changing
  the default.

## 12. Conclusion

resvg solves the problem that QtSvg cannot render mermaid SVGs usably. merman
brings Mermaid generation down from seconds in QuickJS to about ten milliseconds
and removes the JS chain of mermaid.js, dom_shim and path_bbox. With both in
place, most of the compatibility code in `mermaid_svg_cleanup` can probably go.

Decided:

- an explicit list of diagram types, not `all-diagrams`;
- no formulas inside Mermaid diagrams, `math` is not built;
- QuickJS stays, MathJax and highlight.js do not change;
- only Qt 5.15.2 + MSVC2019 x86/x64 is verified, Linux/WSL not for now;
- merman is vendored like resvg, as prebuilt DLLs; the default build does not
  call cargo.

Follow the A/B/C/D order of section 10: integrate behind switches, test with
real documents and keep both backends as a fallback before changing the
defaults.
