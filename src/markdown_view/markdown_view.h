#ifndef FILE_MARKDOWN_MARKDOWN_VIEW_H_
#define FILE_MARKDOWN_MARKDOWN_VIEW_H_

#include <array>
#include <memory>
#include <optional>

#include <QColor>
#include <QElapsedTimer>
#include <QHash>
#include <QPixmap>
#include <QString>
#include <QUrl>
#include <QVector>
#include <QWidget>

#include "markdown_theme.h"
#include "markdown_types.h"

class MarkdownRenderContext;
class MdRenderJob;
struct MdHtmlResult;
struct MdViewCorePrepared;
class QFileSystemWatcher;
class QLiteHtmlWidget;
class QPrinter;

// Maps a copy: link (a code block's "Copy" button) to the source to copy.
// Returns empty for other links and unknown ids; the caller then leaves the
// clipboard alone instead of clearing what the user had there. A free function
// so it can be tested: qlitehtml paints code blocks itself, so synthetic mouse
// events cannot reach the link.
QString CopyTextForLink(const QUrl& url, const QHash<QString, QString>& blocks);

// Resource callback: the bytes behind an image or formula URL, with two guards:
// - data: URIs must be PNG and decode to at most 16 MB, or a malicious document
//   could fill the memory with gigabytes of base64.
// - Local files must be inside base_dir, so <img src="/etc/passwd"> or
//   file:///.../.ssh/id_rsa is not read. Canonical paths are compared, so
//   symlinks count by their target. With an empty base, every local file is
//   refused.
QByteArray ReadResourceForUrl(const QUrl& url, const QString& base_dir);

// Swaps every <img> that ReadResourceForUrl would refuse (remote URLs, local
// files outside base_dir, missing or undecodable files) for an inline
// <span class="img-missing"> holding its alt text, or its file name when the
// alt is empty. Without this a failed image still takes the size its
// width/height attributes declare and shows nothing. Replaced URLs are
// appended to failed_urls when it is not null.
QString ReplaceUnloadableImages(const QString& html, const QString& base_dir,
                                QVector<QUrl>* failed_urls);

// Makes a stable image token (mj:f/<sha256> or mj:m/<sha256>) from a render
// key. A free function so it can be tested: the token has to match the QUrl
// that qlitehtml parses from it.
QString MakeImageToken(const QString& prefix, const QString& cache_key);

enum class MarkdownImageKind {
  kFormula,
  kMermaid,
};

// Source of a formula or Mermaid image. Ordinary images have none.
struct MarkdownImageInfo {
  MarkdownImageKind kind = MarkdownImageKind::kFormula;
  QString source;
  bool display = false;
};

// An image pinned by the current document. The provider paints the pixmap.
// Export writes png_bytes unchanged (the PNG the worker encoded, also stored on
// disk), or re-encodes the pixmap when they are empty.
struct PinnedImage {
  QPixmap pixmap;
  QByteArray png_bytes;
};

// Markdown preview widget: loads a .md file, renders it with the built-in
// styles and reloads it when the file changes. It only renders. Link clicks are
// passed on as they are, except copy: links, which it handles itself (see
// ApplyDocument); whether a local .md opens here or elsewhere is up to the
// host. No qlitehtml types appear in this header, so the backend can change
// without touching callers.
//
// Built-in interaction: Ctrl+wheel, Ctrl+= and Ctrl+- zoom (0.3 to 5.0), Ctrl+0
// resets it, Ctrl+C copies the selection (it must be intercepted because
// QAbstractScrollArea's default key handling swallows Copy).
class MarkdownView : public QWidget {
  Q_OBJECT

 public:
  // Find options. Not QTextDocument::FindFlags: a host should not have to pull
  // in QTextDocument for a few enum values.
  enum FindFlag {
    FindNoFlag = 0,
    FindBackward = 1,
    FindCaseSensitively = 2,
    FindWholeWords = 4,
  };
  Q_DECLARE_FLAGS(FindFlags, FindFlag)
  explicit MarkdownView(QWidget* parent = nullptr);
  ~MarkdownView() override;

  // Loads from disk; true on success. The file's directory is the base URL for
  // relative images and links. On failure the view shows the reason and goes
  // back to having no document.
  bool LoadFile(const QString& path);
  // Sets the text directly. The base URL is exactly base_dir (empty = none),
  // never the previous document's directory, or relative images would silently
  // resolve against it.
  void SetContent(const QString& markdown, const QString& base_dir);
  // Shows a placeholder page at once without changing the committed document's
  // state; the next commit replaces it. Gives feedback while a slow document or
  // theme change runs, so the old page does not look frozen.
  void ShowPlaceholder(const QString& text);
  // The last committed file; a new file shows up here after renderFinished.
  QString current_file() const { return committed_file_; }
  // Both ways of loading count: LoadFile sets current_file_, SetContent only
  // sets markdown_, so checking the file alone would always give false after
  // SetContent. Reflects the last commit only; a document still rendering
  // counts from renderFinished.
  bool has_document() const { return has_committed_; }
  // Whether a generation is being parsed or rendered. Hosts use it to avoid
  // scrolling the old document.
  bool is_rendering() const { return rendering_; }
  // The file being rendered (empty for SetContent without a file).
  QString pending_file() const {
    return rendering_ ? current_file_ : QString();
  }
  // Cancels the current dispatch. Its results are filtered by request_id; the
  // workers themselves still finish.
  void CancelPendingRender();

  // Scrolls to an anchor in the page. The user writes a slug (#title), which is
  // mapped to an element id here. An unknown slug is passed through, so that
  // litehtml can find hand-written ones like <a name="x">.
  void ScrollToAnchor(const QString& anchor);

  // Finds and selects a match, scrolling to it. When wrapped is not null, every
  // call sets it to whether the search wrapped around to the start, so the host
  // can say so. Returns false when there is no match and leaves the selection
  // alone. incremental=true searches from the start of the selection, for
  // find-as-you-type; the default searches from its end, for F3 or Enter.
  bool FindText(const QString& text, FindFlags flags, bool* wrapped = nullptr,
                bool incremental = false, int* match_index = nullptr,
                int* match_count = nullptr);
  // Clears the find or mouse selection; hosts call it when the find box is
  // emptied.
  void ClearSelection();
  // Unloads the document: cancels a running render, stops the file watcher,
  // clears current_file, and has_document becomes false. The committed HTML
  // stays on screen until the host shows something else.
  void ClearDocument();
  bool has_selection() const;
  // Exports HTML plus a resource folder of the same name; see the
  // implementation for which images are copied or embedded. Returns false while
  // rendering or without a committed document.
  bool ExportHtml(const QString& html_path, QString* error = nullptr) const;
  // Pixels of an image URL: mj: tokens, data: PNGs and local images inside the
  // document's directory. Remote images give a null QPixmap.
  QPixmap ImagePixmap(const QUrl& url) const;
  // Source of an mj: image; nullopt for ordinary images.
  std::optional<MarkdownImageInfo> ImageInfo(const QUrl& url) const;
  // URLs of the document's formula and Mermaid images, ready for ImagePixmap
  // and ImageInfo. Hosts use them for keyboard access. Ordinary <img> images
  // are not included.
  QVector<QUrl> GeneratedImageUrls() const;
  // Prints, or exports a PDF. The host provides the QPrinter; this widget does
  // not deal with files or output formats. The page is laid out again for print
  // media and painted page by page. Pages are slices of the layout, so a long
  // element can be cut at a page break.
  void Print(QPrinter* printer);

  // Code block line numbers (off by default). Changing it re-renders the
  // document and keeps the scroll position.
  void SetCodeLineNumbers(bool enabled);
  bool code_line_numbers() const { return code_line_numbers_; }
  // Formula and Mermaid rendering (on by default). When off, $...$ is shown as
  // it is, mermaid fences become code blocks, and no JS payload is loaded.
  void SetFormulaRenderingEnabled(bool enabled);
  bool formula_rendering_enabled() const { return formula_rendering_enabled_; }
  void SetMermaidRenderingEnabled(bool enabled);
  bool mermaid_rendering_enabled() const { return mermaid_rendering_enabled_; }
  // Mermaid engine. Changing it re-renders the document and keeps the scroll
  // position.
  void SetMermaidBackend(MarkdownMermaidBackend backend);
  MarkdownMermaidBackend mermaid_backend() const { return mermaid_backend_; }
  // Formula engine. Changing it re-renders the document the same way.
  void SetFormulaBackend(MarkdownFormulaBackend backend);
  MarkdownFormulaBackend formula_backend() const { return formula_backend_; }
  // Text and code fonts (default: the theme's). Applied on top of any theme
  // or host stylesheet; the text size also sizes formulas and diagram
  // labels, and the text family is used for diagram labels. Out-of-range
  // sizes fall back to the default. Re-renders and keeps the scroll.
  void SetDocumentFonts(const MarkdownFonts& fonts);
  const MarkdownFonts& document_fonts() const { return fonts_; }
  // GitHub admonitions vs MPE callouts. MPE is the default: inline text after
  // the marker is the callout title, matching Markdown Preview Enhanced.
  void SetAdmonitionMode(MarkdownAdmonitionMode mode);
  MarkdownAdmonitionMode admonition_mode() const { return admonition_mode_; }
  // Theme (Light by default): switches the stylesheet, formula colour and
  // Mermaid theme together, re-renders and keeps the scroll position. Caches
  // need no clearing because the theme is part of the key. When MD_MARKDOWN_CSS
  // is active, that file stays the CSS and only formulas and Mermaid change, so
  // colours may not match; switching then logs one qWarning.
  void SetTheme(MarkdownTheme theme);
  MarkdownTheme theme() const { return theme_; }
  // Host stylesheet: the complete CSS for a theme. An empty string removes it
  // and falls back to MD_MARKDOWN_CSS or the built-in theme. It takes
  // precedence over MD_MARKDOWN_CSS and does not trigger the theme mismatch
  // warning.
  void SetThemeStyleSheet(MarkdownTheme theme, const QString& css);
  // Extra CSS added after the theme's base CSS (host, MD_MARKDOWN_CSS or
  // built-in), for small overrides such as font size or line height. An empty
  // string removes it; the base CSS is not affected.
  void AppendThemeStyleSheet(MarkdownTheme theme, const QString& css);
  // Page background: Qt::transparent makes it transparent, any other colour
  // fills the html viewport. Without a call nothing changes. Transparency also
  // needs CSS that makes html and body transparent.
  void SetPageBackground(const QColor& color);
  // Zoom (0.3 to 5.0). Repeated calls apply once, 150 ms after the last, so not
  // every step lays out the whole page. Changing the document, finding and
  // jumping to an anchor apply a pending zoom first.
  void SetZoomFactor(qreal factor);
  qreal zoom() const { return zoom_; }
  // Zooms by the built-in step; buttons and shortcuts share the same steps.
  void ZoomIn();
  void ZoomOut();
  void ResetZoom();

  // Vertical scroll position in litehtml document coordinates, as in
  // viewportScrolled. For restoring history: the host stores the value and
  // never touches the scroll bar.
  int ScrollPosition() const;
  void SetScrollPosition(int y);
  // Document and viewport height in virtual pixels. DocumentHeight is 0 without
  // a document. For a reading progress bar; rendering does not use them.
  int DocumentHeight() const;
  int ViewportHeight() const;
  // Number of full litehtml layouts so far. A height-only resize does not add
  // one; width, zoom and document changes do. For tests and troubleshooting.
  int layout_count() const;
  // This view's render status (loads nothing), and resetting its counters.
  MarkdownRendererStatus renderer_status() const;
  void ResetRendererStats();
  // Statistics and stage timings of the last committed document, and the view's
  // request history.
  MarkdownDocumentStats document_stats() const { return document_stats_; }
  MarkdownRenderTimings last_render_timings() const {
    return last_render_timings_;
  }
  MarkdownRenderHistory render_history() const { return render_history_; }
  // Diagnostics: trace logs to qt.markdown.render, dump_directory receives
  // intermediate files. The HTML does not change, so nothing is re-rendered.
  void SetDiagnostics(const MarkdownDiagnostics& diagnostics);
  MarkdownDiagnostics diagnostics() const;

  // The document's headings in order; anchor can go straight to ScrollToAnchor.
  // Rebuilt by every ApplyDocument, which emits outlineChanged.
  const QVector<MarkdownHeading>& outline() const { return outline_; }
  // The document's structural blocks, from the same source as the HTML. section
  // is the index of the top-level heading, -1 before the first. Rebuilt by
  // every ApplyDocument.
  const QVector<MarkdownBlock>& blocks() const { return blocks_; }
  // A heading's y in the document, in vertical scroll bar units. 0 is valid (a
  // heading at the very top); an unknown anchor gives nullopt.
  std::optional<int> AnchorY(const QString& anchor) const;

  // This view's render options and counters; lives as long as the view.
  MarkdownRenderContext& render_context();
  const MarkdownRenderContext& render_context() const;
  // Persistent render cache (on by default): formula and Mermaid images are
  // stored in QStandardPaths::CacheLocation/markdown-render, or in the
  // directory set by SetRenderCacheDirectory.
  void SetPersistentRenderCacheEnabled(bool enabled);
  bool persistent_render_cache_enabled() const;
  void SetRenderCacheDirectory(const QString& dir);
  // Deletes only this module's formula/ and mermaid/ subdirectories, nothing
  // else in the root directory.
  void ClearPersistentRenderCache();

 signals:
  void linkClicked(const QUrl& url);
  // Left click on an image (press and release on the same one, not a link) and
  // requests for its context menu. Hosts use ImageInfo() and ImagePixmap() to
  // preview, save or show the source.
  void imageClicked(const QUrl& url);
  void imageContextMenuRequested(const QPoint& global_pos, const QUrl& url);
  void loadFailed(const QString& path, const QString& reason);
  // The outline changed after a document rebuild, including clearing.
  void outlineChanged();
  // The vertical scroll position changed; hosts use it to find the current
  // section.
  void viewportScrolled(int y);
  // The requested zoom changed; the layout follows within 150 ms.
  void zoomChanged(qreal factor);
  // Rendering finished; engine flags and counters in renderer_status() are up
  // to date.
  void renderStatusChanged();
  // Render progress: completed/total as a percentage; total == 0 means no
  // tasks.
  void renderProgress(quint64 request_id, int completed, int total,
                      int in_flight);
  // A dispatch finished and was committed; hosts filter old ones by request_id.
  void renderFinished(quint64 request_id);
  // The file changed on disk and was reloaded.
  void documentReloaded();
  // A local resource (image) could not be read. data: URIs and mj: tokens do
  // not count.
  void resourceLoadFailed(const QUrl& url);
  // A code block's "Copy" link put its source on the clipboard.
  void codeCopied();

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void initUi();
  void initSignals();
  void ApplyDocument(bool preserve_scroll = false,
                     bool notify_document_reloaded = false);
  // Parses, collects, checks caches and dispatches; runs in the event loop.
  void StartRender(quint64 request_id);
  // Results of the core pipeline are back on the GUI thread; prepared already
  // holds the rasterized images.
  void OnCoreRenderFinished(quint64 request_id,
                            std::shared_ptr<MdHtmlResult> result,
                            std::shared_ptr<MdViewCorePrepared> prepared);
  void CommitRender(quint64 request_id);
  // Re-renders and keeps the vertical scroll position, for the switches.
  void ReapplyDocument();
  QString CssForTheme(MarkdownTheme theme) const;
  void ApplyPageBackground();
  void ShowMessage(const QString& text);
  void WatchCurrentFile();
  void UnwatchAll();
  // Runs once a burst of file/folder notifications has settled.
  void OnFileChanged();
  void OnReloadTick();
  // Re-reads the file; re-renders, keeping the scroll, only on new text.
  void ReloadIfChanged();
  // Re-watches a file that a save replaced, then reloads it in place.
  void ReloadReplacedFile();
  void SetZoom(qreal factor);
  // Timer handler: applies the last zoom step.
  void ApplyPendingZoom();
  // Applies a pending zoom now, before finding or jumping to an anchor.
  void FlushPendingZoom();
  // Drops the cached anchor positions. Called when the document changes; layout
  // changes are detected through layoutCount.
  void InvalidateAnchorYCache();

  // Render options and counters.
  std::unique_ptr<MarkdownRenderContext> context_;
  // The current core job; cancelled when the document changes.
  std::shared_ptr<MdRenderJob> core_job_;
  std::shared_ptr<MdHtmlResult> pending_core_result_;
  std::shared_ptr<MdViewCorePrepared> pending_core_prepared_;
  QLiteHtmlWidget* html_ = nullptr;
  QFileSystemWatcher* watcher_ = nullptr;
  // Waits for the file to come back after a delete-and-recreate save; see
  // OnFileChanged.
  QTimer* reload_timer_ = nullptr;
  // Debounces watcher notifications before OnFileChanged reads the file.
  QTimer* settle_timer_ = nullptr;
  // Merges zoom steps: repeated wheel or key events apply only the last one.
  QTimer* zoom_timer_ = nullptr;
  int reload_attempts_ = 0;
  QString markdown_;
  QString current_file_;
  QString committed_file_;
  QString base_dir_;
  // Resource callbacks check paths against the last committed document's
  // directory; it must not change while a new one is being dispatched.
  QString committed_base_dir_;
  QString committed_markdown_;
  // Export source; keeps every <img> as written.
  QString committed_html_;
  // What the widget shows: committed_html_ after ReplaceUnloadableImages.
  QString committed_view_html_;
  bool has_committed_ = false;
  // The placeholder is only temporary screen content; cancelling uses this to
  // go back to the committed page.
  bool placeholder_visible_ = false;
  int placeholder_scroll_ = 0;
  // Code block id to source text, for the "Copy" links; rebuilt by every
  // ApplyDocument.
  QHash<QString, QString> code_blocks_;
  // Heading slug to element id, for anchors in the page; also rebuilt by every
  // ApplyDocument.
  QHash<QString, QString> heading_ids_;
  // Image token to pinned image of the current document. ApplyDocument clears
  // it first; the provider reads only this.
  QHash<QString, PinnedImage> document_pixmaps_;
  // mj: token to formula or Mermaid source, for the current document.
  QHash<QString, MarkdownImageInfo> image_info_;
  // The document's headings, from the same source as heading_ids_.
  QVector<MarkdownHeading> outline_;
  // The document's structural blocks, from the same render as the HTML on
  // screen.
  QVector<MarkdownBlock> blocks_;
  // Anchor to document y. litehtml's anchorY searches the DOM tree, too slow to
  // call per heading and frame while scrolling, so the first query fills the
  // whole table.
  mutable QHash<QString, int> anchor_y_cache_;
  mutable bool anchor_y_cache_dirty_ = true;
  // Layout generation the cache belongs to; a height-only resize does not
  // change it, so the cache survives.
  mutable int anchor_y_layout_count_ = -1;
  qreal zoom_ = 1.0;
  bool code_line_numbers_ = false;
  bool formula_rendering_enabled_ = true;
  bool mermaid_rendering_enabled_ = true;
  MarkdownAdmonitionMode admonition_mode_ = MarkdownAdmonitionMode::kMpe;
  MarkdownMermaidBackend mermaid_backend_ = MarkdownMermaidBackend::kAuto;
  MarkdownFormulaBackend formula_backend_ = MarkdownFormulaBackend::kAuto;
  MarkdownTheme theme_ = MarkdownTheme::Light;
  MarkdownFonts fonts_;
  // CSS set by the host per theme; empty = MD_MARKDOWN_CSS or the built-in one.
  std::array<QString, kMarkdownThemeCount> theme_style_sheets_{};
  // Added when rendering only, so SetThemeStyleSheet still means "replace all".
  std::array<QString, kMarkdownThemeCount> theme_style_sheet_appends_{};
  QColor page_background_ = Qt::transparent;
  bool page_background_set_ = false;
  // Numbers the source and final HTML of each ApplyDocument in dumps.
  int dump_apply_index_ = 0;

  // Async render state. pending_* is used on the GUI thread only; the committed
  // tables stay untouched until the commit.
  quint64 render_request_id_ = 0;
  quint64 active_request_id_ = 0;
  bool rendering_ = false;
  bool pending_notify_reload_ = false;
  bool pending_notify_viewport_ = false;
  std::optional<int> pending_scroll_;
  int pending_total_ = 0;
  int pending_completed_ = 0;
  int pending_in_flight_ = 0;
  MarkdownEngineStatus highlight_engine_status_;
  MarkdownEngineStatus formula_engine_status_;
  MarkdownEngineStatus mermaid_engine_status_;
  QElapsedTimer request_clock_;
  MarkdownRenderTimings pending_timings_;
  MarkdownRenderTimings last_render_timings_;
  MarkdownDocumentStats document_stats_;
  MarkdownRenderHistory render_history_;
};

Q_DECLARE_OPERATORS_FOR_FLAGS(MarkdownView::FindFlags)

#endif  // FILE_MARKDOWN_MARKDOWN_VIEW_H_
