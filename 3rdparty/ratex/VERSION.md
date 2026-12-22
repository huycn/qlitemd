# Prebuilt RaTeX versions

| Date | RaTeX | Rust | Target | File | SHA256 |
| --- | --- | --- | --- | --- | --- |
| 2026-12-21 | 0.1.16 | 1.100.0 | x86_64-pc-windows-msvc | bin/win-x64/ratex_ffi.dll | 54d518195f42a63dfc79ee417342009fe91c7690b408613db3d2334e3b2ddc5a |
| 2026-12-21 | 0.1.16 | 1.100.0 | x86_64-pc-windows-msvc | bin/win-x64/ratex_ffi.dll.lib | ab9b6f3df062d94c3662f026795bbdfd8edd09802da987baeb8027b79c20355f |
| 2026-12-21 | 0.1.16 | 1.100.0 | i686-pc-windows-msvc | bin/win-x86/ratex_ffi.dll | 868d9b0c5a2c317734b06a49b01cedbeb920262b15730ba761dd8c1bb6633fb3 |
| 2026-12-21 | 0.1.16 | 1.100.0 | i686-pc-windows-msvc | bin/win-x86/ratex_ffi.dll.lib | 07d2c5546c4090872a97215216c97e84619f5b1fd66c76998edca345e5176ce9 |
| 2026-12-21 | 0.1.16 | 1.100.0 | x86_64-unknown-linux-gnu | bin/linux-x64/libratex_ffi.so | ffd7606906a34943743d5a5a22716689affd9bc70187c34aad137ce726dc438e |

- Source: https://github.com/erweixin/RaTeX v0.1.16, MIT
- **Local patch**: `patches/ratex/0001-add-svg-ffi.patch` adds
  `ratex_render_svg` and the `font_size`, `padding` and `stroke_width` options
- Build commands, each in its vcvars environment:

```bat
cargo build --release --target x86_64-pc-windows-msvc -p ratex-ffi
cargo build --release --target i686-pc-windows-msvc -p ratex-ffi
```

Linux x64 (in an Ubuntu 20.04 container, then
`strip --strip-unneeded`; stored as `bin/linux-x64/libratex_ffi.so`):

```bash
cargo build --release -p ratex-ffi
```

- Take `ratex_ffi.dll` and `ratex_ffi.dll.lib` from `target/<triple>/release/`
- To upgrade: apply the patch again, rebuild, update this table with the new
  SHA256, and run the MARKDOWN tests
