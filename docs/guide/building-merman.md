# Building merman

qlitemd uses merman-ffi as **prebuilt binaries** (`merman_ffi.dll`, import
library and headers in `3rdparty/merman/`). Development, CI and end users do not
need Rust. This guide covers one case only: **the maintainer rebuilding the DLLs
to upgrade merman**.

It is written for the maintainer. Problems with building merman from source are
outside qlitemd's support; please report them upstream.

## 1. Setup (once)

1. **VS x64/x86 toolchain**: build x64 in the VS Native Tools x64 prompt and x86
   in a `vcvars32` environment. Rust's MSVC link step depends on it.
2. **Rust**: `rust-toolchain.toml` of merman 0.9.2 pins **1.95.0**; rustup picks
   that toolchain by itself.
3. **x86 target**: the pinned toolchain only comes with the x64 std, so add it:

   ```bat
   rustup target add i686-pc-windows-msvc --toolchain 1.95.0-x86_64-pc-windows-msvc
   ```

4. The merman source root needs a `Cargo.lock`; the build uses `--locked` so
   dependencies do not drift.

## 2. Build

Use qlitemd's explicit feature list, without `math`, `all-diagrams`,
`layout-elk` and `layout-cytoscape`:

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

x64:

```bat
cd /d D:\path\to\merman-<version>
cargo build -p merman-ffi --release --locked ^
  --target x86_64-pc-windows-msvc ^
  --no-default-features ^
  --features svg,diagram-flowchart,diagram-sequence,diagram-class,diagram-state,diagram-er,diagram-gantt,diagram-pie,diagram-journey,diagram-git-graph,diagram-mindmap,diagram-timeline,diagram-quadrant-chart,diagram-requirement
```

x86:

```bat
cd /d D:\path\to\merman-<version>
cargo build -p merman-ffi --release --locked ^
  --target i686-pc-windows-msvc ^
  --no-default-features ^
  --features svg,diagram-flowchart,diagram-sequence,diagram-class,diagram-state,diagram-er,diagram-gantt,diagram-pie,diagram-journey,diagram-git-graph,diagram-mindmap,diagram-timeline,diagram-quadrant-chart,diagram-requirement
```

Output:

```text
target\x86_64-pc-windows-msvc\release\merman_ffi.dll
target\x86_64-pc-windows-msvc\release\merman_ffi.dll.lib
target\i686-pc-windows-msvc\release\merman_ffi.dll
target\i686-pc-windows-msvc\release\merman_ffi.dll.lib
```

`merman_ffi.lib` is a very large static library that qlitemd does not use; take
only `merman_ffi.dll` and `merman_ffi.dll.lib`.

## 3. Checking the output

```bat
:: Architecture: 8664 for x64, 14c for x86
dumpbin /headers target\x86_64-pc-windows-msvc\release\merman_ffi.dll | findstr machine

:: Exported entry point
dumpbin /exports target\x86_64-pc-windows-msvc\release\merman_ffi.dll | findstr merman_get_native_api
```

Expected size with the current features: about 16.7 MB for x64 and 13.2 MB for
x86. Much smaller usually means a missing feature; much larger, that
`all-diagrams` or `layout-elk` was enabled by mistake.

## 4. Adding it to the repository

1. Build x64 and x86 as in section 2.
2. Replace the DLLs and import libraries in `3rdparty/merman/`.
3. Copy the three headers from `crates/merman-ffi/include/`.
4. Update `3rdparty/merman/VERSION.md`: merman and Rust versions, target, build
   date, features, SHA256.
5. Check `LICENSE-MIT`, `LICENSE-APACHE` and `THIRD_PARTY_NOTICES.md`.
6. Run `ctest -L MARKDOWN`, then compare the output of `MD_MARKDOWN_DUMP` in
   bulk.
7. The x86 ABI requires 8-byte alignment: `MermanNativeEngineToken` and
   `MermanNativeResult` must be `alignas(8)` in the integration code.

## 5. What we do not do

- Install Rust or call cargo in the default CMake build or in CI.
- Add `target/` or `vendor/` to the repository.
- Enable `math` (formulas stay with the formula engines), ELK or Cytoscape.
- Answer questions like "my Rust environment does not build it": follow
  section 1, or use the prebuilt DLLs in the repository.
