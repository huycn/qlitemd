# Prebuilt merman versions

| Date | merman | Rust | Target | File | SHA256 | Notes |
| --- | --- | --- | --- | --- | --- | --- |
| 2026-12-21 | 0.13.1 | 1.100.0 | x86_64-pc-windows-msvc | bin/win-x64/merman_ffi.dll | 70f5dd4f36d16ff4a42934bbe97b39039cae2efeae0674e3e7d0453e65bbb4f9 | VS2022 (MSVC 14.44), `native-distribution` profile |
| 2026-12-21 | 0.13.1 | 1.100.0 | i686-pc-windows-msvc | bin/win-x86/merman_ffi.dll | f1df778cf0789a97c1df36bd3704133d0ce3fd3ec0e4fcbf52a1b19c065db3ba | VS2022 (MSVC 14.44), `native-distribution` profile |
| 2026-12-21 | 0.13.1 | 1.100.0 | x86_64-unknown-linux-gnu | bin/linux-x64/libmerman_ffi.so | 8f32fb2beaf360663eb1ca0f63862bc2896d48a2e188a8826537a46c43123628 | `native-distribution` profile, Ubuntu 20.04 container (glibc 2.31), `strip --strip-unneeded` |

Build command for x64. For x86 use `--target i686-pc-windows-msvc` in a
`vcvars32.bat` environment:

```bash
cargo build -p merman-ffi --profile native-distribution --locked \
  --target x86_64-pc-windows-msvc \
  --no-default-features \
  --features svg,parity-svg,layout-dagre,diagram-flowchart,diagram-sequence,diagram-class,\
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
