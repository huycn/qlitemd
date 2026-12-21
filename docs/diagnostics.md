# Diagnostics

`MarkdownView` exposes render counters through `renderer_status()`,
`last_render_timings()` and `render_history()`.

`MarkdownDiagnostics` has two optional switches:

- `trace`: emit stage-level timing messages (`qt.markdown.render`).
- `dump_directory`: write intermediate HTML and payload artifacts. The
  environment variable `MD_MARKDOWN_DUMP` does the same.

Both are off by default. The dump directory must be writable.
