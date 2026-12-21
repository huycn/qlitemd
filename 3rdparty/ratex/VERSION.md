# Prebuilt RaTeX versions

| Date | RaTeX | Rust | Target | File | SHA256 |
| --- | --- | --- | --- | --- | --- |
| 2026-10-23 | 0.1.15 | 1.90.0 | x86_64-pc-windows-msvc | bin/win-x64/ratex_ffi.dll | ae8315ac1aa91c03fc2e1e90817f2271db204d2898a0d468cfb4babbe9f19caa |
| 2026-10-23 | 0.1.15 | 1.90.0 | x86_64-pc-windows-msvc | bin/win-x64/ratex_ffi.dll.lib | 13e507c1a03798efabdcc24ed3096ba94fa56245c58d7030bafa387408c08a47 |
| 2026-10-23 | 0.1.15 | 1.90.0 | i686-pc-windows-msvc | bin/win-x86/ratex_ffi.dll | 0a297a47af78004a88b22307594b932d53038b7c7570dab6459e8ae613d10311 |
| 2026-10-23 | 0.1.15 | 1.90.0 | i686-pc-windows-msvc | bin/win-x86/ratex_ffi.dll.lib | 45ab2c91fe36bef1ecd77d03cc26b2b6b6d07e690d4c1c0237657de294af8ddb |
| 2026-10-23 | 0.1.15 | 1.99.1 | x86_64-unknown-linux-gnu | bin/linux-x64/ratex_ffi.so | 57fa23f45b0d072442acb8dfa93ef67112cf0479e6f936b6d6522fced02dd25e |

- Source: https://github.com/erweixin/RaTeX v0.1.15 (built from the local copy
  `D:\software\aa-sources\RaTeX-0.1.15`), MIT
- **Local patch**: `patches/ratex/0001-add-svg-ffi.patch` adds
  `ratex_render_svg` and the `font_size`, `padding` and `stroke_width` options
- Build commands, each in its vcvars environment:

```bat
cargo build --release --target x86_64-pc-windows-msvc -p ratex-ffi
cargo build --release --target i686-pc-windows-msvc -p ratex-ffi
```

Linux x64 (in WSL; the output `libratex_ffi.so` is stored as
`bin/linux-x64/ratex_ffi.so`):

```bash
cargo build --release -p ratex-ffi
```

- Take `ratex_ffi.dll` and `ratex_ffi.dll.lib` from `target/<triple>/release/`
- To upgrade: apply the patch again, rebuild, update this table with the new
  SHA256, and run the MARKDOWN tests
