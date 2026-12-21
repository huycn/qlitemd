# Architecture

The repository has three layers:

1. `src/mdhtml/` is the Qt-free core (`qlitemd_mdhtml`). `MdHtmlPipeline`
   parses Markdown, collects render tasks, waits on three worker lanes
   (highlight, formula, Mermaid) and assembles deterministic HTML plus SVG
   assets. Font metrics are injectable; the default implementation is a
   deterministic approximation.
2. `src/markdown_view/` is the Qt widget (`qlitemd::markdown_view`).
   `MarkdownView` embeds qlitehtml in a QWidget, turns the core's SVG assets
   into QPixmaps with resvg or QtSvg, keeps the persistent PNG cache, and owns
   navigation, selection, zoom, export and image lookup.
3. `apps/qt_md_liteviewer/` is the application, `qtmdview`: windows, the
   single instance, settings, themes, find bar and outline.

Everything is linked statically into `qtmdview` except Qt and the prebuilt
native backends (resvg, merman, RaTeX). qlitehtml, QuickJS, merman, resvg and
md4c types stay out of the widget's and the pipeline's public headers.

Formulas and Mermaid compile both engines in and switch at render time: native
RaTeX/merman first, with a per-item QuickJS fallback. SVGs are rasterized with
resvg by default; `QLITEMD_SVG_BACKEND=qtsvg` selects QtSvg.

Dependencies are pinned under `3rdparty/`; patches are recorded under
`3rdparty/patches/`.
