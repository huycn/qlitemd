# Building resvg

qlitemd uses resvg as **prebuilt binaries** (`resvg.dll` and `resvg.h` in
`3rdparty/resvg/`). Development, CI and end users do not need Rust. This guide
covers one case only: **the maintainer rebuilding the DLLs to upgrade resvg**.

It is written for the maintainer. Problems with building resvg from source are
outside qlitemd's support; please report them upstream
(https://github.com/linebender/resvg).

## 1. Setup (once)

1. **VS x64 toolchain**: an installed VS2019 or VS2022 is enough. Build in its
   x64 Native Tools prompt, because Rust's `link.exe` needs the MSVC
   environment. A plain Git Bash finds Git's own GNU link.exe instead and fails
   with `extra operand`.
2. **Rust**: install rustup (https://rustup.rs) with
   `stable-x86_64-pc-windows-msvc` as the default toolchain. The current
   binaries were built with Rust 1.100.0.
3. **x86 target**, for a 32-bit DLL:

   ```bat
   rustup target add i686-pc-windows-msvc
   ```

4. Pinning the version: put a `rust-toolchain.toml` in the resvg source root
   (optional but recommended):

   ```toml
   [toolchain]
   channel = "1.100.0"
   ```

   qlitemd does not depend on this file; it only keeps builds on the
   maintainer's machine reproducible.

## 2. Build

The official release archive (`resvg-<version>.tar.xz`) already contains
`vendor/` and `.cargo/config`, so it **builds offline** without fetching crates. A checkout of
the release tag works too; build it with `--locked`.

x64 (qlitemd's main configuration):

```bat
:: VS x64 Native Tools prompt
cd /d D:\path\to\resvg-<version>
cargo build --release -p resvg-capi
:: Output: target\release\resvg.dll
```

x86 (for the 32-bit Qt 5.15.2 configuration):

```bat
:: VS x86 Native Tools prompt (vcvars32)
cd /d D:\path\to\resvg-<version>
cargo build --release --target i686-pc-windows-msvc -p resvg-capi
:: Output: target\i686-pc-windows-msvc\release\resvg.dll
```

Notes:

- `default-members` contains only the CLI, so the C library is built **only with
  `-p resvg-capi`**.
- The cdylib gives both `resvg.dll` and `resvg.dll.lib` (import library); add
  both to the repository.
- With `--target`, the output is in `target\<triple>\release\`, separate from
  host builds.
- Leave the default features alone. `text` and `system-fonts` are required for
  the `<text>` in mermaid SVGs.

## 3. Checking the output

```bat
:: 1. Architecture (8664 for x64, 14c for x86)
dumpbin /headers target\release\resvg.dll | findstr machine

:: 2. Exported symbols
dumpbin /exports target\release\resvg.dll | findstr resvg_render

:: 3. CLI smoke test (resvg.exe is in the same directory)
resvg.exe smoke.svg out.png
```

Expected size: about 3.8 MB for an x64 release build. Much smaller (under 2 MB,
say) usually means features were turned off; check the default features in
`crates/c-api/Cargo.toml`.

## 4. Adding it to the repository

1. Download the new release archive and verify its SHA256 (GitHub releases show
   the digest).
2. Build `resvg.dll` for x64 and x86 as in section 2 and check them as in
   section 3.
3. Replace the DLLs, `resvg.dll.lib` and `resvg.h` in `3rdparty/resvg/`, all
   from the same version, and record the resvg version, Rust version, build date
   and SHA256 in `3rdparty/resvg/VERSION.md`.
4. Check the license in NOTICE's resvg entry (Apache-2.0 OR MIT).
5. Run `ctest -L MARKDOWN`, then compare the output of `MD_MARKDOWN_DUMP` in
   bulk for rendering regressions.
6. Update the CHANGELOG and commit as usual.

## 5. What we do not do

- Install Rust or build resvg in CI.
- Add `vendor/` (about 146 MB) or `target/` to the repository.
- Answer questions like "my Rust environment does not build it": follow
  section 1, or use the prebuilt DLLs in the repository.
