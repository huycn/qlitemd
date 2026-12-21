# Prebuilt merman versions

| Date | merman | Rust | Target | File | SHA256 | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 2026-10-22 | 0.9.2 | 1.95.0 (stable-msvc) | x86_64-pc-windows-msvc | bin/win-x64/merman_ffi.dll | 5cec12a118e1c1056ab068c1d7ee653c7e02bb8d57c7e9ed0edacc560b2d76e6 | VS2019 x64, release profile |
| 2026-10-22 | 0.9.2 | 1.95.0 (stable-msvc) | i686-pc-windows-msvc | bin/win-x86/merman_ffi.dll | 18e3a69e7d9e7a6ed0bf7f7cebfcba0f62f694bc93920bd05bbbe7579371ef7a | VS2019 x86, release profile |
| 2026-10-23 | 0.9.2 | 1.95.0 | x86_64-unknown-linux-gnu | bin/linux-x64/merman_ffi.so | d021927bf1f3cacfc4b53e8a8acd269b3a394fa60e8aefce45e16f8defec81e7 | WSL x64; libmerman_ffi.so renamed to merman_ffi.so |

Build command for x64. For x86 use `--target i686-pc-windows-msvc` in a
`vcvars32.bat` environment:

```bash
cargo build -p merman-ffi --release --locked \
  --target x86_64-pc-windows-msvc \
  --no-default-features \
  --features svg,diagram-flowchart,diagram-sequence,diagram-class,\
diagram-state,diagram-er,diagram-gantt,diagram-pie,diagram-journey,\
diagram-git-graph,diagram-mindmap,diagram-timeline,\
diagram-quadrant-chart,diagram-requirement
```

- `math` is off: formulas inside Mermaid diagrams are out of scope; document
  formulas do not go through merman.
- `layout-elk` and `layout-cytoscape` are off, to avoid ELK (EPL-2.0).
- Headers: `include/merman.h`, `include/merman_text_measurement_abi.h`,
  `include/merman_resource_contract.h`.
- License: MIT OR Apache-2.0 (`LICENSE-MIT`, `LICENSE-APACHE` here); see
  `THIRD_PARTY_NOTICES.md` for third-party notices.
- Runtime dependency: the VC++ runtime, as for the Qt application; the package
  includes it.
- To upgrade, see `docs/guide/building-merman.md`.
