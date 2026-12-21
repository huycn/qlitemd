# Qt widget layer

`qlitemd::markdown_view` (target `qlitemd_markdown_view`) is the widget used
by `qtmdview`: `MarkdownView`, the qlitehtml integration, SVG rasterizing, the
disk PNG cache and the themes. Parsing, highlighting, formulas and Mermaid
come from the Qt-free core in `src/mdhtml`; this layer turns the core's SVG
assets into pixmaps behind `mj:` image tokens.

See `docs/architecture.md` and `docs/rendering.md`.
