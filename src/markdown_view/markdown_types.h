#ifndef FILE_MARKDOWN_MARKDOWN_TYPES_H_
#define FILE_MARKDOWN_MARKDOWN_TYPES_H_

#include <QByteArray>
#include <QString>

// A rendered formula or diagram as the disk cache stores it: the PNG and its
// 1x layout size (the bitmap itself is supersampled).
struct CachedImage {
  QByteArray png_bytes;
  int layout_width = 0;
  int layout_height = 0;
  bool isNull() const {
    return png_bytes.isEmpty() || layout_width < 1 || layout_height < 1;
  }
};

// Outline entry: level is 1 to 6, text is the heading without inline tags,
// anchor is the final slug (duplicates get -1, -2 and so on) and can go
// straight to MarkdownView::ScrollToAnchor().
struct MarkdownHeading {
  int level = 0;
  QString text;
  QString anchor;
};

// Mirror of the core MdBlock model. Values match md_types.h and must stay in
// sync; markdown_view.cpp asserts the mapping at compile time.
enum class MarkdownBlockKind : quint8 {
  kParagraph = 0,
  kHeading = 1,
  kBlockQuote = 2,
  kList = 3,
  kListItem = 4,
  kTaskItem = 5,
  kCodeBlock = 6,
  kMathBlock = 7,
  kMermaid = 8,
  kTable = 9,
  kImage = 10,
  kHtmlBlock = 11,
  kAdmonition = 12,
  kFootnoteDef = 13,
  kThematicBreak = 14,
  kOther = 15,
};

enum class MarkdownAdmonitionKind : quint8 {
  kNone = 0,
  kNote = 1,
  kInfo = 2,
  kTip = 3,
  kImportant = 4,
  kWarning = 5,
  kCaution = 6,
  kDanger = 7,
  kSuccess = 8,
  kQuestion = 9,
};

enum class MarkdownMermaidDiagram : quint8 {
  kUnknown = 0,
  kFlowchart = 1,
  kSequence = 2,
  kClass = 3,
  kState = 4,
  kEr = 5,
  kGantt = 6,
  kPie = 7,
  kJourney = 8,
  kGitGraph = 9,
  kMindmap = 10,
  kTimeline = 11,
};

struct MarkdownBlock {
  MarkdownBlockKind kind = MarkdownBlockKind::kOther;
  int ordinal = 0;
  int parent = -1;
  int section = -1;
  int level = 0;
  MarkdownAdmonitionKind admonition = MarkdownAdmonitionKind::kNone;
  MarkdownMermaidDiagram mermaid_kind = MarkdownMermaidDiagram::kUnknown;
  quint32 inline_flags = 0;
  int children = 0;
  QString language;
};

enum class MarkdownAdmonitionMode {
  kGithub = 0,
  kMpe = 1,
};

// Mermaid engine, chosen at run time. A request for a backend that is not
// compiled in degrades to the other one. With kAuto the core decides per
// diagram: merman first, mermaid.js if it fails.
enum class MarkdownMermaidBackend {
  kAuto = 0,
  kNative = 1,
  kQuickjs = 2,
};

// Formula engine, chosen at run time: native RaTeX, or MathJax in QuickJS.
enum class MarkdownFormulaBackend {
  kAuto = 0,
  kNative = 1,
  kQuickjs = 2,
};

// Document fonts chosen by the host. An empty family or a size of 0 keeps
// the theme's default for that field. Text applies to the body (headings
// scale from it) and also sets diagram labels and formula size; code
// applies to code blocks, and its family to inline code too.
struct MarkdownFonts {
  QString text_family;
  int text_size_px = 0;
  QString code_family;
  int code_size_px = 0;

  bool operator==(const MarkdownFonts& other) const {
    return text_family == other.text_family &&
           text_size_px == other.text_size_px &&
           code_family == other.code_family &&
           code_size_px == other.code_size_px;
  }
  bool operator!=(const MarkdownFonts& other) const {
    return !(*this == other);
  }
};

enum class MarkdownTheme {
  Light,
  Dark,
};

// Diagnostic switches: trace logs each stage; a non-empty dump_directory
// receives intermediate files. Both are off by default. The counters always
// run.
struct MarkdownDiagnostics {
  bool trace = false;
  QString dump_directory;
};

// Whether an engine has produced output for this view yet.
struct MarkdownEngineStatus {
  bool loaded = false;
};

// Counters of one view.
struct MarkdownContextStatus {
  quint64 renders = 0;
  quint64 failures = 0;
  quint64 disk_cache_hits = 0;
  quint64 disk_cache_misses = 0;
  quint64 image_cache_hits = 0;
  quint64 image_cache_misses = 0;
};

struct MarkdownRendererStatus {
  MarkdownEngineStatus highlighter;
  MarkdownEngineStatus formula;
  MarkdownEngineStatus mermaid;
  MarkdownContextStatus highlight_context;
  MarkdownContextStatus formula_context;
  MarkdownContextStatus mermaid_context;
  MarkdownContextStatus image_context;
};

struct MarkdownDocumentStats {
  int source_chars = 0;
  int html_chars = 0;
  int headings = 0;
  int code_blocks = 0;
  int formulas = 0;
  int mermaid_blocks = 0;
};

struct MarkdownRenderTimings {
  qint64 parse_ms = 0;
  qint64 collect_ms = 0;
  qint64 worker_ms = 0;
  qint64 worker_max_ms = 0;
  qint64 assemble_ms = 0;
  qint64 layout_ms = 0;
  qint64 total_ms = 0;
};

struct MarkdownRenderHistory {
  quint64 requests_started = 0;
  quint64 requests_finished = 0;
  quint64 requests_cancelled = 0;
  quint64 stale_results = 0;
  quint64 failed_worker_results = 0;
};

// Options of one view: cache directory, limits and diagnostics. The defaults
// are MarkdownView's default behavior.
struct MarkdownRenderContextOptions {
  bool persistent_cache_enabled = true;
  // Empty = QStandardPaths::CacheLocation + "/markdown-render"; otherwise this
  // module's cache root itself.
  QString cache_directory;
  // Disk cache limits.
  int formula_cache_entries = 512;
  int mermaid_cache_entries = 64;
  qint64 formula_cache_bytes = 16LL * 1024 * 1024;
  qint64 mermaid_cache_bytes = 128LL * 1024 * 1024;
  MarkdownDiagnostics diagnostics;
};

#endif  // FILE_MARKDOWN_MARKDOWN_TYPES_H_
