# Markdown rendering: precompiled qjsc bytecode

Status: adopted and implemented (evaluated 2026-10-19). All JS payloads in this
repository are compiled to bytecode at build time and no longer read as source
from qrc.

## 1. The question

With the JS payloads (highlight 66 KB, MathJax 1.6 MB, mermaid 3.5 MB; five
files in all) stored as source in qrc, the first load has to parse them in
QuickJS with `JS_Eval`, which makes a cold start noticeably slow. Is it worth
compiling them to bytecode with qjsc at build time? Three criteria:

1. cold load time (A/B on the same baseline, not across versions);
2. binary size;
3. effort of upgrading the upstream JS packages.

## 2. Method

- A/B on isolated branches of the project as it was before the extraction, with
  the master of that time as the baseline.
- Two CMake switches for the evaluation only (not part of this repository):
  - `MARKDOWN_JS_BYTECODE=ON/OFF`: source in qrc or qjsc bytecode;
  - `MARKDOWN_QRC_COMPRESS=ON/OFF`: explicit qrc compression, to check the
    default behavior.
- Time: `bench_cold_load` (on the evaluation branch) prints
  `MarkdownEngineStatus.first_load_ms` of the three engines and the first
  `ApplyDocument` of a sample with one formula, one code block and one mermaid
  diagram. Offscreen, disk cache in an empty temporary directory (a hit would
  skip loading), median of 5 runs per variant.
- Size: `md_viewer.exe`, fully linked with `/INCREMENTAL:NO`. Incremental
  linking only ever grows the exe, which made the first round of data useless
  (see section 6).

## 3. Implementation

The current implementation follows the evaluation branch and has only this one
path:

| File | Role |
|---|---|
| `src/markdown/CMakeLists.txt` | Compiles the five JS files to C arrays with the in-tree `qjsc` (`-C -s -s -N`) |
| `src/markdown/markdown_bytecode.h` | Declares the five `extern "C"` byte arrays |
| `code_highlighter.cpp` / `formula_renderer.cpp` / `mermaid_renderer.cpp` | `JS_ReadObject(JS_READ_OBJ_BYTECODE)` + `JS_EvalFunction` |
| `src/markdown/render_cache.cpp` | Hashes the bytecode arrays for the persistent cache key |
| `src/markdown/markdown_res.qrc` | Theme CSS only; all JS entries removed |

## 4. Data

### 4.1 Cold load time (median of 5, x86 RelWithDebInfo, offscreen)

| Measure | A before (source in qrc) | B bytecode | Δ |
|---|---|---|---|
| highlight cold load | 15 ms | 5 ms | -67% |
| MathJax cold load | 171 ms | 31 ms | -82% |
| Mermaid cold load | 732 ms | 85 ms | **-88%** |
| First ApplyDocument (all three + layout) | 1566 ms | 669 ms | **-57%** |

Correctness: with B, the test suite of that time passed 17/17 (16 tests and the
benchmark).

### 4.2 Binary size (md_viewer.exe, /INCREMENTAL:NO)

| Variant | Size | Notes |
|---|---|---|
| A before | 5 570 048 B | rcc **already compresses by default** (measured) |
| B bytecode | 8 470 016 B | +2.9 MB (+52%) |
| C qrc + explicit compress | 5 570 048 B | byte-identical to A, no gain |

The payloads themselves: 5 308 243 B of JS source (far less once compressed in
qrc) against 5 617 262 B of bytecode (`md_hl` 130 640 + `md_mj` 1 517 232 +
`md_mm` 3 929 115 + `md_ds` 36 422 + `md_pb` 3 853), which is not compressed and
goes into the exe 1:1.

### 4.3 Upgrade rehearsal

Changed `highlight.min.js` (one more comment line), rebuilt: the `qjsc:` step
reran by itself through `DEPENDS` (timestamp of `md_hl.c` 10:23 → 10:31),
`test_code_highlighter` passed, change reverted. Upgrading a JS package needs no
manual registration, so the effort is the same as with qrc.

## 5. Conclusion

**Use bytecode.** The first cold load of a document with diagrams drops from
1.57 s to 0.67 s for 2.9 MB more in the exe. Explicit qrc compression gains
nothing because it is already the default, so there is no size trade-off to be
had there. Upgrades are no harder.

Notes on the implementation:

1. Keep only the bytecode path, not the evaluation switches.
2. Accept only the in-tree `qjsc` target. Bytecode from another qjsc version in
   PATH has a different BC_VERSION and would only fail at run time, permanently
   (FailLoad), so this must be caught when configuring.
3. The persistent cache key hashes the bytecode arrays; otherwise it would miss
   changes to the payloads.
4. x64 and WSL were not measured (x86 only this time). On WSL the bytecode comes
   from that build tree's own qjsc, so nothing stands in the way.
5. The todo "measure payload compression again" can be dropped (already
   compressed by default, no gain from the switch).

## 6. Pitfalls of the experiment

- **Payloads twice**: if the qrc template of the bytecode variant keeps its JS
  entries, both bytecode and source end up in the exe (the first B build was
  14.5 MB because of this).
- **Incremental linking**: RelWithDebInfo uses `/DEBUG`, which makes MSVC link
  incrementally by default. The exe then only grows and its size means nothing;
  build all variants with `/INCREMENTAL:NO` before comparing.
- **Disk cache**: clear the persistent cache before measuring a cold load. A hit
  skips the engine entirely and `first_load_ms` is 0.

## 7. Reproducing

The evaluation switches and `bench_cold_load` are not in this repository, so
only the data and the conclusions are kept here. To measure again, temporarily
add an equivalent benchmark to the current build, and make sure to use an empty
cache directory and the same linker options.
