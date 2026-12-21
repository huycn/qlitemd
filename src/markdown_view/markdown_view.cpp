#include "markdown_view.h"

#include <cmath>
#include <limits>
#include <memory>
#include <thread>
#include <utility>

#include <QBuffer>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QGuiApplication>
#include <QImage>
#include <QImageReader>
#include <QKeyEvent>
#include <QKeySequence>
#include <QPalette>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <QScrollBar>
#include <QShortcut>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>

#include "html_escape.h"
#include "markdown_fonts.h"
#include "markdown_render_context.h"
#include "markdown_render_context_internal.h"
#include "markdown_theme.h"
#include "markdown_types.h"
#include "md_pipeline.h"
#include "md_types.h"
#if defined(QLITEMD_MDHTML_SVG_QTSVG)
#include "mermaid_svg_cleanup.h"
#endif
#include "qlitehtmlwidget.h"
#include "qt_md_font_metrics.h"
#include "render_cache.h"
#include "render_diagnostics.h"
#include "render_keys.h"
#include "svg_rasterizer.h"

namespace {

// The public MarkdownBlock mirrors the core MdBlock. Keep the numeric values
// identical so the conversion stays a static_cast.
#define QLITEMD_ASSERT_KIND(name)                            \
  static_assert(static_cast<int>(MarkdownBlockKind::name) == \
                    static_cast<int>(MdBlockKind::name),     \
                "MarkdownBlockKind drifted from MdBlockKind: " #name)
QLITEMD_ASSERT_KIND(kParagraph);
QLITEMD_ASSERT_KIND(kHeading);
QLITEMD_ASSERT_KIND(kBlockQuote);
QLITEMD_ASSERT_KIND(kList);
QLITEMD_ASSERT_KIND(kListItem);
QLITEMD_ASSERT_KIND(kTaskItem);
QLITEMD_ASSERT_KIND(kCodeBlock);
QLITEMD_ASSERT_KIND(kMathBlock);
QLITEMD_ASSERT_KIND(kMermaid);
QLITEMD_ASSERT_KIND(kTable);
QLITEMD_ASSERT_KIND(kImage);
QLITEMD_ASSERT_KIND(kHtmlBlock);
QLITEMD_ASSERT_KIND(kAdmonition);
QLITEMD_ASSERT_KIND(kFootnoteDef);
QLITEMD_ASSERT_KIND(kThematicBreak);
QLITEMD_ASSERT_KIND(kOther);
#undef QLITEMD_ASSERT_KIND

#define QLITEMD_ASSERT_ADMONITION(name)                 \
  static_assert(                                        \
      static_cast<int>(MarkdownAdmonitionKind::name) == \
          static_cast<int>(MdAdmonitionKind::name),     \
      "MarkdownAdmonitionKind drifted from MdAdmonitionKind: " #name)
QLITEMD_ASSERT_ADMONITION(kNone);
QLITEMD_ASSERT_ADMONITION(kNote);
QLITEMD_ASSERT_ADMONITION(kInfo);
QLITEMD_ASSERT_ADMONITION(kTip);
QLITEMD_ASSERT_ADMONITION(kImportant);
QLITEMD_ASSERT_ADMONITION(kWarning);
QLITEMD_ASSERT_ADMONITION(kCaution);
QLITEMD_ASSERT_ADMONITION(kDanger);
QLITEMD_ASSERT_ADMONITION(kSuccess);
QLITEMD_ASSERT_ADMONITION(kQuestion);
#undef QLITEMD_ASSERT_ADMONITION

#define QLITEMD_ASSERT_DIAGRAM(name)                    \
  static_assert(                                        \
      static_cast<int>(MarkdownMermaidDiagram::name) == \
          static_cast<int>(MdMermaidDiagram::name),     \
      "MarkdownMermaidDiagram drifted from MdMermaidDiagram: " #name)
QLITEMD_ASSERT_DIAGRAM(kUnknown);
QLITEMD_ASSERT_DIAGRAM(kFlowchart);
QLITEMD_ASSERT_DIAGRAM(kSequence);
QLITEMD_ASSERT_DIAGRAM(kClass);
QLITEMD_ASSERT_DIAGRAM(kState);
QLITEMD_ASSERT_DIAGRAM(kEr);
QLITEMD_ASSERT_DIAGRAM(kGantt);
QLITEMD_ASSERT_DIAGRAM(kPie);
QLITEMD_ASSERT_DIAGRAM(kJourney);
QLITEMD_ASSERT_DIAGRAM(kGitGraph);
QLITEMD_ASSERT_DIAGRAM(kMindmap);
QLITEMD_ASSERT_DIAGRAM(kTimeline);
#undef QLITEMD_ASSERT_DIAGRAM

struct MdViewPreparedAsset {
  QString token;
  MarkdownImageInfo info;
  QImage image;
  QByteArray png;
  int width = 0;
  int height = 0;
};

}  // namespace

// Images rasterized by the wait thread. QImage is safe off the GUI thread;
// QPixmap conversion happens in OnCoreRenderFinished.
struct MdViewCorePrepared {
  QVector<MdViewPreparedAsset> assets;
  QString body_html;
  // body_html with unloadable images swapped for alt-text labels; what the
  // widget shows. Export keeps body_html so remote links survive.
  QString view_body_html;
  QVector<QUrl> failed_images;
  int formula_failures = 0;
  int mermaid_failures = 0;
  int formula_disk_hits = 0;
  int mermaid_disk_hits = 0;
  int disk_hits = 0;
};

namespace {

// Waiting for a delete-and-recreate save: check every 100 ms for up to 5
// seconds.
constexpr int kReloadIntervalMs = 100;
constexpr int kReloadMaxAttempts = 50;
// How long the file and its folder must be quiet before the file is read
// again. Editors and agents often save in bursts (write, rename, touch), and
// one reload per burst keeps the view from re-rendering mid-save.
constexpr int kSettleDelayMs = 500;

// Zoom in steps of 1.1. Text gets blurry above this range and unreadable below.
constexpr qreal kZoomStep = 1.1;
constexpr qreal kZoomMin = 0.3;
constexpr qreal kZoomMax = 5.0;
// Apply the last zoom step this long after zooming stops; too short and every
// wheel notch lays out the page.
constexpr int kZoomApplyDelayMs = 150;

// An unreadable qrc file is a build problem and should not happen at run time,
// but losing all styles breaks the layout of tables, code and images. Fall back
// to a minimal stylesheet and log it.
QString LoadCssResource(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    qWarning() << "markdown: theme css missing from resources:" << path;
    return QStringLiteral(
        "body { font-family: sans-serif; font-size: 15px;"
        " line-height: 1.6; margin: 0; }\n"
        ".md-page { padding: 16px 24px; }\n"
        "pre, code { font-family: monospace; }\n"
        "pre { background: #f6f8fa; padding: 8px; overflow-x: auto; }\n"
        "table { border-collapse: collapse; }\n"
        "table th, table td { border: 1px solid #d0d7de;"
        " padding: 4px 8px; }\n"
        "img { max-width: 100%; }\n"
        ".img-missing { border: 1px dashed #888888; padding: 0 4px; }\n"
        ".math-display { display: block; margin: 10px auto; }\n"
        ".mermaid-wrap { text-align: center; margin: 12px 0; }\n"
        "img.mermaid { max-width: 100%; height: auto; }\n");
  }
  return QString::fromUtf8(file.readAll());
}

// Theme CSS from qrc, read once per theme since it cannot change.
const QString& DefaultCssFromResources(MarkdownTheme theme) {
  static const QString kCss[kMarkdownThemeCount] = {
      LoadCssResource(ThemeCssResource(MarkdownTheme::Light)),
      LoadCssResource(ThemeCssResource(MarkdownTheme::Dark)),
  };
  return kCss[ThemeIndex(theme)];
}

QUrl BaseUrlForDir(const QString& base_dir) {
  if (base_dir.isEmpty()) {
    return QUrl();
  }
  QUrl base = QUrl::fromLocalFile(base_dir);
  base.setPath(base.path() + QLatin1Char('/'));
  return base;
}

QUrl ResolveImageUrl(const QString& src, const QString& base_dir) {
  const QString unescaped = UnescapeHtml(src);
  const QUrl url = QUrl::fromEncoded(unescaped.toUtf8(), QUrl::TolerantMode);
  if (url.scheme().isEmpty() || url.isRelative()) {
    return BaseUrlForDir(base_dir).resolved(url);
  }
  return url;
}

QByteArray PixmapToPng(const QPixmap& pixmap) {
  if (pixmap.isNull()) {
    return {};
  }
  QByteArray bytes;
  QBuffer buffer(&bytes);
  if (!buffer.open(QIODevice::WriteOnly) || !pixmap.save(&buffer, "PNG")) {
    return {};
  }
  return bytes;
}

QByteArray DecodeDataUriImage(const QUrl& url) {
  const QString text = url.toString();
  if (!text.startsWith(QLatin1String("data:"), Qt::CaseInsensitive)) {
    return {};
  }
  const int comma = text.indexOf(QLatin1Char(','));
  if (comma < 0) {
    return {};
  }
  const QString meta = text.mid(5, comma - 5);
  const QString payload = text.mid(comma + 1);
  QByteArray raw;
  if (meta.contains(QLatin1String(";base64"), Qt::CaseInsensitive)) {
    raw = QByteArray::fromBase64(payload.toLatin1());
  } else {
    raw = QUrl::fromPercentEncoding(payload.toUtf8()).toUtf8();
  }
  if (raw.isEmpty()) {
    return {};
  }
  QImage image;
  if (!image.loadFromData(raw)) {
    return {};
  }
  QByteArray png;
  QBuffer buffer(&png);
  if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
    return {};
  }
  return png;
}

QString ExportImageExtension(const QUrl& url) {
  QString suffix = QFileInfo(url.toLocalFile()).suffix().toLower();
  static const QRegularExpression kSafeSuffix(QStringLiteral("^[a-z0-9]+$"));
  if (!kSafeSuffix.match(suffix).hasMatch()) {
    suffix = QStringLiteral("png");
  }
  return suffix;
}

QString CssOverridePath() {
  static const QString kPath = qEnvironmentVariable("MD_MARKDOWN_CSS");
  return kPath;
}

// With the override active, a theme change only affects formulas and Mermaid,
// so any theme but Light would silently mismatch the CSS. Warn once per
// process.
void WarnThemeCssMismatch() {
  static bool warned = false;
  if (warned) {
    return;
  }
  warned = true;
  qWarning() << "markdown: MD_MARKDOWN_CSS overrides theme css;"
                " SetTheme only changes formula/mermaid colors";
}

// MD_MARKDOWN_CSS=<file> overrides the qrc styles, to tune CSS without
// rebuilding; it is off by default, like MD_MERMAID_DUMP. The variable is read
// once. The file is cached by modification time, so ApplyDocument does not
// reread it but an edit shows when the document is reopened. An unreadable file
// falls back to qrc. The theme argument is ignored while the override is
// active: only the CSS is replaced, not the formula and Mermaid colours.
QString LoadDefaultCss(MarkdownTheme theme) {
  const QString override_path = CssOverridePath();
  if (!override_path.isEmpty()) {
    static QString cached_css;
    static QDateTime cached_modified;
    static qint64 cached_size = -1;
    static bool have_cached = false;
    const QFileInfo info(override_path);
    const QDateTime modified = info.lastModified();
    if (!have_cached || modified != cached_modified ||
        info.size() != cached_size) {
      QFile file(override_path);
      if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "markdown: MD_MARKDOWN_CSS set but unreadable,"
                   << override_path;
        // Failures are not cached, so the file is used once it is back.
        return DefaultCssFromResources(theme);
      }
      cached_css = QString::fromUtf8(file.readAll());
      cached_modified = modified;
      cached_size = info.size();
      have_cached = true;
    }
    return cached_css;
  }
  return DefaultCssFromResources(theme);
}

QColor SearchHighlightColor(MarkdownTheme theme) {
  // Keep the document mark in the same color family as the side-panel search
  // results. The alpha keeps the underlying text color readable.
  return theme == MarkdownTheme::Dark ? QColor(255, 214, 102, 90)
                                      : QColor(255, 196, 0, 72);
}

QString WrapDocument(const QString& body, const QString& css) {
  // The body is wrapped in .md-page, which carries the padding and any width
  // limit or centring the host wants. In qlitehtml body is always the size of
  // the viewport (see the hit-test comment in container_qpainter.cpp), so
  // max-width and auto margins do not work on it; a normal div does.
  return QStringLiteral(
             "<!DOCTYPE html><html><head><meta charset=\"utf-8\">"
             "<style>%1</style></head><body>"
             "<div class=\"md-page\">%2</div></body></html>")
      .arg(css, body);
}

bool ReadMarkdownFile(const QString& path, QString* text) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
    return false;
  }
  *text = QString::fromUtf8(file.readAll());
  return true;
}

// Process-wide core pipeline. Qt font metrics are created on the GUI thread
// on first use and shared by every worker; the pipeline itself is never torn
// down (its lanes own long-lived QuickJS/merman state).
MdHtmlPipeline& CorePipeline() {
  static MdHtmlPipeline* pipeline = [] {
    MdPipelineOptions options;
    options.font_metrics = std::make_shared<QtMdFontMetrics>();
    return new MdHtmlPipeline(options);
  }();
  return *pipeline;
}

MdColor ToMdColor(const QColor& color) {
  MdColor out;
  out.r = static_cast<uint8_t>(color.red());
  out.g = static_cast<uint8_t>(color.green());
  out.b = static_cast<uint8_t>(color.blue());
  out.a = static_cast<uint8_t>(color.alpha());
  return out;
}

QString AssetKindName(const MdAsset& asset) {
  return asset.kind == MdAssetKind::Formula ? QStringLiteral("formula")
                                            : QStringLiteral("mermaid");
}

// A non-default document font changes formula size and diagram labels, so
// it joins the asset keys. The default adds nothing: tokens and persistent
// cache entries from before font settings existed stay valid.
QString BodyFontKey(const MdBodyFont& font) {
  if (font == MdBodyFont()) {
    return QString();
  }
  return QStringLiteral("|font:%1:").arg(font.size_px) +
         QString::fromStdString(MdBodyFontFamily(font));
}

// Keep the adapter's historical mj: token scheme: public APIs, the qlitehtml
// pixmap callback and ExportHtml all key on it.
QString AssetToken(const MdAsset& asset, MarkdownTheme theme,
                   const QColor& formula_color,
                   MarkdownMermaidBackend mermaid_backend,
                   MarkdownFormulaBackend formula_backend,
                   const QString& font_key) {
  if (asset.kind == MdAssetKind::Formula) {
    return MakeImageToken(
        QStringLiteral("f/"),
        FormulaRenderKey(QString::fromStdString(asset.source), asset.display,
                         formula_color, formula_backend) +
            font_key);
  }
  return MakeImageToken(QStringLiteral("m/"),
                        MermaidRenderKey(QString::fromStdString(asset.source),
                                         theme, mermaid_backend) +
                            font_key);
}

QString AssetDiskKey(const MdAsset& asset, MarkdownTheme theme,
                     const QColor& formula_color,
                     MarkdownMermaidBackend mermaid_backend,
                     MarkdownFormulaBackend formula_backend,
                     const QString& font_key) {
  if (asset.kind == MdAssetKind::Formula) {
    return MakeRenderCacheKey(
        QStringLiteral("formula"),
        QString::fromStdString(asset.source).trimmed(),
        FormulaRenderKey(QString::fromStdString(asset.source), asset.display,
                         formula_color, formula_backend) +
            font_key);
  }
  return MakeRenderCacheKey(
      QStringLiteral("mermaid"), QString::fromStdString(asset.source),
      MermaidRenderVariant(theme, mermaid_backend) + font_key);
}

bool RasterizeAssetSvg(const MdAsset& asset, QImage* image, QString* error) {
  QString svg = QString::fromStdString(asset.image.svg);
#if defined(QLITEMD_MDHTML_SVG_QTSVG)
  // QtSvg needs the compatibility pass the old Mermaid renderer applied;
  // resvg consumes merman's output as-is.
  if (asset.kind == MdAssetKind::Mermaid) {
    svg = CleanSvg(svg);
    svg = InlineSvgCss(svg, MermaidFontFamily());
    svg = InlineSvgMarkers(svg);
  }
#endif
  qreal scale = 2.0;
  constexpr qreal kMaxRasterPixels = 4096.0 * 4096.0;
  const qreal area = qreal(asset.image.width) * qreal(asset.image.height);
  if (area > 0.0 && area * scale * scale > kMaxRasterPixels) {
    scale = std::sqrt(kMaxRasterPixels / area);
  }
  return RasterizeSvg(svg.toUtf8(),
                      QSizeF(asset.image.width, asset.image.height), scale,
                      MermaidFontFamily(), image, error);
}

QByteArray EncodePngImage(const QImage& image) {
  QByteArray png;
  QBuffer buffer(&png);
  buffer.open(QIODevice::WriteOnly);
  if (!image.save(&buffer, "PNG")) {
    return {};
  }
  return png;
}

// Runs on the wait thread: turns every core SVG into a QImage, reusing the
// persistent PNG cache when possible, and rewrites asset URLs back to mj:
// tokens. GUI work (QPixmap) is left to OnCoreRenderFinished.
void PrepareCoreAssets(const MdHtmlResult& result, MarkdownTheme theme,
                       const QColor& formula_color,
                       MarkdownFormulaBackend formula_backend,
                       MarkdownMermaidBackend mermaid_backend,
                       const RenderCacheConfig& formula_config,
                       const RenderCacheConfig& mermaid_config,
                       const QString& font_key, const QString& base_dir,
                       MdViewCorePrepared* prepared) {
  prepared->body_html = QString::fromStdString(result.html);
  for (const MdAsset& asset : result.assets) {
    const QString token =
        AssetToken(asset, theme, formula_color, mermaid_backend,
                   formula_backend, font_key);
    MdViewPreparedAsset entry;
    entry.token = token;
    if (asset.kind == MdAssetKind::Formula) {
      entry.info.kind = MarkdownImageKind::kFormula;
      entry.info.source = QString::fromStdString(asset.source);
      entry.info.display = asset.display;
    } else {
      entry.info.kind = MarkdownImageKind::kMermaid;
      entry.info.source = QString::fromStdString(asset.source);
      entry.info.display = false;
    }

    const QString kind_name = AssetKindName(asset);
    const RenderCacheConfig& config =
        asset.kind == MdAssetKind::Formula ? formula_config : mermaid_config;
    const QString disk_key =
        AssetDiskKey(asset, theme, formula_color, mermaid_backend,
                     formula_backend, font_key);
    CachedImage cached;
    if (config.enabled &&
        LoadRenderCacheEntry(config, kind_name, disk_key, &cached) &&
        !cached.isNull()) {
      entry.image = QImage::fromData(cached.png_bytes);
      if (!entry.image.isNull()) {
        entry.png = cached.png_bytes;
        entry.width = cached.layout_width;
        entry.height = cached.layout_height;
        ++prepared->disk_hits;
        if (asset.kind == MdAssetKind::Formula) {
          ++prepared->formula_disk_hits;
        } else {
          ++prepared->mermaid_disk_hits;
        }
      }
    }

    if (entry.image.isNull()) {
      QString raster_error;
      if (!RasterizeAssetSvg(asset, &entry.image, &raster_error) ||
          entry.image.isNull()) {
        if (asset.kind == MdAssetKind::Formula) {
          ++prepared->formula_failures;
        } else {
          ++prepared->mermaid_failures;
        }
        continue;
      }
      entry.width = qMax(1, asset.image.width);
      entry.height = qMax(1, asset.image.height);
      entry.png = EncodePngImage(entry.image);
      if (config.enabled && !entry.png.isEmpty()) {
        StoreRenderCacheEntry(
            config, kind_name, disk_key,
            CachedImage{entry.png, entry.width, entry.height});
      }
    }

    prepared->assets.push_back(std::move(entry));
    prepared->body_html.replace(
        QStringLiteral("qlitemd-asset:") + QString::fromStdString(asset.id),
        token);
  }
  prepared->view_body_html = ReplaceUnloadableImages(
      prepared->body_html, base_dir, &prepared->failed_images);
}

}  // namespace

QString MakeImageToken(const QString& prefix, const QString& cache_key) {
  const QByteArray digest =
      QCryptographicHash::hash(cache_key.toUtf8(), QCryptographicHash::Sha256)
          .toHex();
  return QStringLiteral("mj:") + prefix + QString::fromLatin1(digest);
}

namespace {

const QString& PngDataUriPrefix() {
  static const QString kPrefix = QStringLiteral("data:image/png;base64,");
  return kPrefix;
}

// Bounded on the encoded length: measuring after decoding is too late, the
// memory is already spent.
bool PngDataUriWithinLimit(const QString& text) {
  constexpr int kMaxDecodedBytes = 16 * 1024 * 1024;
  const int encoded_len = text.size() - PngDataUriPrefix().size();
  return encoded_len <= (kMaxDecodedBytes / 3 + 1) * 4;
}

// Canonical path of a local file inside base_dir, or empty when the URL is
// not local, the file is missing, or it lies outside the document folder.
QString LocalResourcePath(const QUrl& url, const QString& base_dir) {
  if (!url.isLocalFile() || base_dir.isEmpty()) {
    return QString();
  }
  const QString base = QFileInfo(base_dir).canonicalFilePath();
  if (base.isEmpty()) {
    return QString();
  }
  const QString path = QFileInfo(url.toLocalFile()).canonicalFilePath();
  if (path.isEmpty()) {
    return QString();
  }
#ifdef Q_OS_WIN
  const Qt::CaseSensitivity kCase = Qt::CaseInsensitive;
#else
  const Qt::CaseSensitivity kCase = Qt::CaseSensitive;
#endif
  if (path.compare(base, kCase) != 0 &&
      !path.startsWith(base + QLatin1Char('/'), kCase)) {
    qWarning() << "markdown: local resource outside the document dir, rejected:"
               << path;
    return QString();
  }
  return path;
}

// Mirrors the gates of ReadResourceForUrl, plus a header probe so a file
// Qt cannot decode counts as broken too.
bool ImageSourceLoadable(const QUrl& url, const QString& base_dir) {
  if (url.scheme() == QLatin1String("mj")) {
    return true;
  }
  const QString text = url.toString();
  if (text.startsWith(PngDataUriPrefix())) {
    return PngDataUriWithinLimit(text);
  }
  const QString path = LocalResourcePath(url, base_dir);
  return !path.isEmpty() && QImageReader(path).canRead();
}

QString AttributeValue(const QString& tag, const QString& name) {
  // The leading whitespace keeps data-src from matching src.
  const QRegularExpression attribute(
      QStringLiteral("\\s%1\\s*=\\s*(?:\"([^\"]*)\"|'([^']*)'|([^\\s>]+))")
          .arg(name),
      QRegularExpression::CaseInsensitiveOption);
  const QRegularExpressionMatch match = attribute.match(tag);
  if (!match.hasMatch()) {
    return QString();
  }
  for (int group = 1; group <= 3; ++group) {
    if (match.capturedStart(group) >= 0) {
      return match.captured(group);
    }
  }
  return QString();
}

QString BrokenImageLabel(const QString& alt, const QUrl& url) {
  const QString text = UnescapeHtml(alt).trimmed();
  if (!text.isEmpty()) {
    return text;
  }
  const QString file_name = url.fileName();
  if (!file_name.isEmpty() && url.scheme() != QLatin1String("data")) {
    return file_name;
  }
  return QCoreApplication::translate("MarkdownView", "image");
}

}  // namespace

// The header describes the two guards. This is a free function so tests can
// call it; the resource callback itself is private to qlitehtml.
QByteArray ReadResourceForUrl(const QUrl& url, const QString& base_dir) {
  // Decodes images embedded as data URIs. A custom scheme would not work here:
  // qlitehtml treats what follows as a host name and expands it like a browser
  // (mj://0 becomes mj://0.0.0.0), so the callback could not match it.
  const QString text = url.toString();
  if (text.startsWith(PngDataUriPrefix())) {
    if (!PngDataUriWithinLimit(text)) {
      qWarning() << "markdown: data URI exceeds the 16MB decode limit";
      return {};
    }
    return QByteArray::fromBase64(
        text.mid(PngDataUriPrefix().size()).toLatin1());
  }

  const QString path = LocalResourcePath(url, base_dir);
  if (path.isEmpty()) {
    return {};
  }
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return file.readAll();
}

QString ReplaceUnloadableImages(const QString& html, const QString& base_dir,
                                QVector<QUrl>* failed_urls) {
  // Quoted attribute values may contain '>', so they are skipped whole.
  static const QRegularExpression kImgTag(
      QStringLiteral("<img\\b(?:[^>\"']|\"[^\"]*\"|'[^']*')*>"),
      QRegularExpression::CaseInsensitiveOption);
  QString output;
  int last = 0;
  QRegularExpressionMatchIterator matches = kImgTag.globalMatch(html);
  while (matches.hasNext()) {
    const QRegularExpressionMatch match = matches.next();
    const QString tag = match.captured(0);
    const QString src = AttributeValue(tag, QStringLiteral("src"));
    if (src.isEmpty()) {
      continue;
    }
    const QUrl url = ResolveImageUrl(src, base_dir);
    if (ImageSourceLoadable(url, base_dir)) {
      continue;
    }
    if (output.isEmpty()) {
      output.reserve(html.size());
    }
    output += html.mid(last, match.capturedStart() - last);
    output += QStringLiteral("<span class=\"img-missing\">") +
              EscapeHtml(BrokenImageLabel(
                  AttributeValue(tag, QStringLiteral("alt")), url)) +
              QStringLiteral("</span>");
    last = match.capturedEnd();
    if (failed_urls != nullptr) {
      failed_urls->append(url);
    }
  }
  if (last == 0) {
    return html;
  }
  output += html.mid(last);
  return output;
}

MarkdownView::MarkdownView(QWidget* parent)
    : QWidget(parent), context_(new MarkdownRenderContext) {
  initUi();
  initSignals();
}

QString CopyTextForLink(const QUrl& url,
                        const QHash<QString, QString>& blocks) {
  if (url.scheme() != QLatin1String("copy")) {
    return QString();
  }
  return blocks.value(url.path());
}

// Defined here because the header only forward-declares the third-party widget,
// and the destructor needs the complete type.
MarkdownView::~MarkdownView() {
  if (core_job_) {
    core_job_->Cancel();
  }
}

void MarkdownView::initUi() {
  setObjectName(QStringLiteral("markdownView"));

  html_ = new QLiteHtmlWidget(this);
  html_->setObjectName(QStringLiteral("markdownHtml"));
  html_->setSearchHighlightColor(SearchHighlightColor(theme_));
  // Change only the family and keep QLiteHtmlWidget's default 16pt. litehtml
  // uses that point size as its pixel base, so the application font's 9pt would
  // shrink every element without its own font size, such as tables.
  QFont document_font = html_->defaultFont();
  document_font.setFamily(font().family());
  html_->setDefaultFont(document_font);
  html_->setResourceHandler([this](const QUrl& url) {
    // A token the provider did not handle is not a failed resource.
    if (url.scheme() == QLatin1String("mj")) {
      return QByteArray();
    }
    const QByteArray data = ReadResourceForUrl(url, committed_base_dir_);
    if (data.isEmpty() && url.scheme() != QLatin1String("data")) {
      emit resourceLoadFailed(url);
    }
    const MarkdownDiagnostics diagnostics = context_->diagnostics();
    if (diagnostics.trace) {
      // A data URI is the whole PNG; do not print it to the log.
      const QString label = url.scheme() == QLatin1String("data")
                                ? QStringLiteral("data URI")
                                : url.toString();
      TraceRender(
          diagnostics,
          QStringLiteral("resource %1: %2 bytes").arg(label).arg(data.size()));
    }
    return data;
  });
  // Serves formula and diagram images: only mj: tokens registered here.
  // Everything else goes through DataCallback.
  html_->setPixmapCallBack([this](const QUrl& url) {
    if (url.scheme() != QLatin1String("mj")) {
      return QPixmap();
    }
    const QString token = QString::fromLatin1(url.toEncoded());
    const auto it = document_pixmaps_.constFind(token);
    if (it == document_pixmaps_.constEnd()) {
      qWarning() << "markdown: pixmap provider miss for" << url;
      return QPixmap();
    }
    return it->pixmap;
  });
  // Zoom keys and Ctrl+C are built into the widget. Wheel events go to the
  // viewport and key presses to the widget, so the filter is on both (see
  // eventFilter).
  html_->setFocusPolicy(Qt::StrongFocus);
  // Hosts call setFocus() on the view; keys (scrolling, Ctrl+C) must then
  // reach the page, not this wrapper.
  setFocusProxy(html_);
  html_->installEventFilter(this);
  html_->viewport()->installEventFilter(this);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->addWidget(html_);
}

void MarkdownView::initSignals() {
  // A copy: link is a code block's "Copy" button. It is not navigation, so it
  // is handled here and the host never sees it.
  connect(html_, &QLiteHtmlWidget::linkClicked, this, [this](const QUrl& url) {
    if (url.scheme() == QLatin1String("copy")) {
      const QString text = CopyTextForLink(url, code_blocks_);
      if (!text.isEmpty()) {
        QGuiApplication::clipboard()->setText(text);
        emit codeCopied();
      }
      return;
    }
    emit linkClicked(url);
  });
  connect(html_, &QLiteHtmlWidget::imageClicked, this,
          &MarkdownView::imageClicked);
  connect(html_, &QLiteHtmlWidget::imageContextMenuRequested, this,
          &MarkdownView::imageContextMenuRequested);

  // Only reports the position; finding the current section is up to the host
  // (see outline()).
  connect(html_->verticalScrollBar(), &QScrollBar::valueChanged, this,
          &MarkdownView::viewportScrolled);

  watcher_ = new QFileSystemWatcher(this);
  // Qt's Windows watcher reports a file only when its modification time
  // moved, and NTFS may publish that time only when the writer closes the
  // file, after the change notification was checked and dropped. A watch on
  // the folder sees every notification, so in-place saves still reload.
  // Both watches feed one debounce timer, so a burst of writes and renames
  // ends in a single read of the settled file.
  settle_timer_ = new QTimer(this);
  settle_timer_->setSingleShot(true);
  settle_timer_->setInterval(kSettleDelayMs);
  connect(settle_timer_, &QTimer::timeout, this, &MarkdownView::OnFileChanged);
  connect(watcher_, &QFileSystemWatcher::fileChanged, settle_timer_,
          [this](const QString&) { settle_timer_->start(); });
  connect(watcher_, &QFileSystemWatcher::directoryChanged, settle_timer_,
          [this](const QString&) { settle_timer_->start(); });

  // Merges zoom steps: only the last one is laid out, once zooming stops.
  zoom_timer_ = new QTimer(this);
  zoom_timer_->setSingleShot(true);
  zoom_timer_->setInterval(kZoomApplyDelayMs);
  connect(zoom_timer_, &QTimer::timeout, this, &MarkdownView::ApplyPendingZoom);

  // Not singleShot: a deleted file may take a while to return; see
  // OnFileChanged.
  reload_timer_ = new QTimer(this);
  reload_timer_->setInterval(kReloadIntervalMs);
  connect(reload_timer_, &QTimer::timeout, this, &MarkdownView::OnReloadTick);

  // Zoom keys use QShortcut (WindowShortcut). eventFilter would need the focus
  // on the preview, which a newly opened window does not have, so Ctrl+= did
  // nothing. A viewer should react whenever its window is active.
  auto add_zoom_shortcut = [this](const QKeySequence& keys, qreal factor,
                                  bool reset) {
    auto* shortcut = new QShortcut(keys, this);
    shortcut->setContext(Qt::WindowShortcut);
    connect(shortcut, &QShortcut::activated, this,
            [this, factor, reset] { SetZoom(reset ? 1.0 : zoom_ * factor); });
  };
  add_zoom_shortcut(QKeySequence::ZoomIn, kZoomStep, false);
  add_zoom_shortcut(QKeySequence::ZoomOut, 1.0 / kZoomStep, false);
  add_zoom_shortcut(QKeySequence(QStringLiteral("Ctrl+=")), kZoomStep, false);
  add_zoom_shortcut(QKeySequence(QStringLiteral("Ctrl+-")), 1.0 / kZoomStep,
                    false);
  add_zoom_shortcut(QKeySequence(QStringLiteral("Ctrl+0")), 1.0, true);
}

bool MarkdownView::eventFilter(QObject* watched, QEvent* event) {
  const bool from_html = watched == html_ || watched == html_->viewport();
  if (from_html && event->type() == QEvent::Wheel) {
    auto* wheel = static_cast<QWheelEvent*>(event);
    if (wheel->modifiers().testFlag(Qt::ControlModifier)) {
      const int delta = wheel->angleDelta().y();
      if (delta != 0) {
        SetZoom(zoom_ * (delta > 0 ? kZoomStep : 1.0 / kZoomStep));
        return true;  // Otherwise the page would scroll too.
      }
    }
  }
  if (from_html && event->type() == QEvent::KeyPress) {
    auto* key = static_cast<QKeyEvent*>(event);
    // QAbstractScrollArea's default key handling swallows Copy, so selected
    // text could not be copied. Zoom keys are not handled here because that
    // would need the focus on the preview; see the QShortcuts in initSignals.
    if (key->matches(QKeySequence::Copy)) {
      const QString selected = html_->selectedText();
      if (!selected.isEmpty()) {
        QGuiApplication::clipboard()->setText(selected);
        return true;
      }
    }
  }
  return QWidget::eventFilter(watched, event);
}

void MarkdownView::SetZoom(qreal factor) {
  const qreal next = qBound(kZoomMin, factor, kZoomMax);
  if (qFuzzyCompare(next, zoom_)) {
    return;
  }
  // Update the visible state first so repeated keys lose no step; the timer
  // applies it to the widget.
  zoom_ = next;
  emit zoomChanged(zoom_);
  zoom_timer_->start();
}

void MarkdownView::SetZoomFactor(qreal factor) { SetZoom(factor); }

void MarkdownView::ZoomIn() { SetZoom(zoom_ * kZoomStep); }

void MarkdownView::ZoomOut() { SetZoom(zoom_ / kZoomStep); }

void MarkdownView::ResetZoom() { SetZoom(1.0); }

int MarkdownView::ScrollPosition() const {
  return html_->verticalScrollBar()->value();
}

void MarkdownView::SetScrollPosition(int y) {
  // A pending zoom changes the layout and moves the scroll value; apply it
  // first.
  FlushPendingZoom();
  html_->verticalScrollBar()->setValue(y);
}

int MarkdownView::DocumentHeight() const {
  return html_ != nullptr ? html_->documentHeight() : 0;
}

int MarkdownView::ViewportHeight() const {
  if (html_ == nullptr) {
    return 0;
  }
  // The scroll bar and DocumentHeight use virtual pixels, so the viewport
  // height must be divided by the zoom, or reading progress is wrong unless
  // zoom is 100%.
  const qreal zoom = html_->zoomFactor();
  if (zoom <= 0.0) {
    return 0;
  }
  return qRound(html_->viewport()->height() / zoom);
}

int MarkdownView::layout_count() const { return html_->layoutCount(); }

void MarkdownView::ApplyPendingZoom() {
  if (qFuzzyCompare(html_->zoomFactor(), zoom_)) {
    return;
  }
  html_->setZoomFactor(zoom_);
  // No need to drop the anchor cache here: the layout generation changed, so
  // the next AnchorY query refills it.
}

void MarkdownView::FlushPendingZoom() {
  zoom_timer_->stop();
  ApplyPendingZoom();
}

bool MarkdownView::LoadFile(const QString& path) {
  QString text;
  if (!ReadMarkdownFile(path, &text)) {
    ClearDocument();
    ShowMessage(QStringLiteral("Cannot open file: %1").arg(path));
    emit loadFailed(path, QStringLiteral("Cannot open file"));
    return false;
  }

  markdown_ = text;
  current_file_ = path;
  base_dir_ = QFileInfo(path).absolutePath();
  WatchCurrentFile();
  ApplyDocument();
  return true;
}

void MarkdownView::SetContent(const QString& markdown,
                              const QString& base_dir) {
  ClearDocument();  // Also clears markdown_ and base_dir_, so do it first.
  markdown_ = markdown;
  base_dir_ = base_dir;
  ApplyDocument();
}

void MarkdownView::ShowPlaceholder(const QString& text) {
  // Store the scroll position only when the first placeholder appears; later
  // calls would read the placeholder's 0.
  if (!placeholder_visible_) {
    placeholder_scroll_ = html_->verticalScrollBar()->value();
  }
  placeholder_visible_ = true;
  zoom_timer_->stop();
  html_->setZoomFactorWithoutRender(zoom_);
  html_->setUrl(BaseUrlForDir(base_dir_));
  // In qlitehtml, vh in padding and height degrades to a bare number, so
  // compute pixels from the viewport height. The line box fills the content
  // area, which centres a single line vertically and lets the theme background
  // cover the page.
  constexpr int kPagePadding = 24;
  const int viewport_height = html_->viewport()->height();
  const int content_height = qMax(0, viewport_height - 2 * kPagePadding);
  html_->setHtml(
      WrapDocument(QStringLiteral("<div style=\"height:%1px; line-height:%2px;"
                                  " text-align:center;\">%3</div>")
                       .arg(content_height)
                       .arg(content_height)
                       .arg(text.toHtmlEscaped()),
                   CssForTheme(theme_)));
}

void MarkdownView::ScrollToAnchor(const QString& anchor) {
  if (anchor.isEmpty()) {
    return;
  }
  // With a pending zoom, anchorY would use the old layout and be clamped to the
  // old maximum.
  FlushPendingZoom();
  // Users write a slug, which may be CJK, while element ids are plain ASCII
  // h-N. ApplyDocument builds the table that maps one to the other. An unknown
  // slug is passed through so litehtml can find hand-written anchors like <a
  // name="x">.
  html_->scrollToAnchor(heading_ids_.value(anchor, anchor));
}

std::optional<int> MarkdownView::AnchorY(const QString& anchor) const {
  if (heading_ids_.constFind(anchor) == heading_ids_.constEnd()) {
    return std::nullopt;
  }
  // The layout generation tells whether the cache is current. A height-only
  // resize keeps it; width, zoom and document changes raise it and the next
  // query refills the cache, regardless of signal order.
  const int layout_count = html_->layoutCount();
  if (anchor_y_cache_dirty_ || anchor_y_layout_count_ != layout_count) {
    // Fill the whole table at once. Hosts walk all headings per frame to find
    // the current section, and one litehtml DOM search per heading would make
    // scrolling slow.
    anchor_y_cache_.clear();
    for (const MarkdownHeading& heading : outline_) {
      const auto id = heading_ids_.constFind(heading.anchor);
      if (id == heading_ids_.constEnd()) {
        continue;
      }
      const int y = html_->anchorY(id.value());
      if (y >= 0) {
        anchor_y_cache_.insert(heading.anchor, y);
      }
    }
    anchor_y_layout_count_ = layout_count;
    // Nothing found means there is no layout yet: stay dirty and retry next
    // time.
    anchor_y_cache_dirty_ = !outline_.isEmpty() && anchor_y_cache_.isEmpty();
  }
  const auto cached = anchor_y_cache_.constFind(anchor);
  if (cached == anchor_y_cache_.constEnd()) {
    return std::nullopt;
  }
  return cached.value();
}

void MarkdownView::InvalidateAnchorYCache() {
  anchor_y_cache_.clear();
  anchor_y_cache_dirty_ = true;
}

bool MarkdownView::FindText(const QString& text, FindFlags flags, bool* wrapped,
                            bool incremental, int* match_index,
                            int* match_count) {
  if (text.isEmpty()) {
    return false;  // Misuse, not "find all": keep selection and scroll.
  }
  // A pending zoom would change the layout within 150 ms and move the match.
  FlushPendingZoom();
  // The widget sets wrapped only when it wraps, which would leave the host's
  // value uninitialized otherwise. Clear it first so every call sets it.
  if (wrapped != nullptr) {
    *wrapped = false;
  }
  if (match_index != nullptr) {
    *match_index = -1;
  }
  if (match_count != nullptr) {
    *match_count = 0;
  }
  QTextDocument::FindFlags qt_flags;
  if (flags & FindFlag::FindBackward) {
    qt_flags |= QTextDocument::FindBackward;
  }
  if (flags & FindFlag::FindCaseSensitively) {
    qt_flags |= QTextDocument::FindCaseSensitively;
  }
  if (flags & FindFlag::FindWholeWords) {
    qt_flags |= QTextDocument::FindWholeWords;
  }
  return html_->findText(text, qt_flags, incremental, wrapped, match_index,
                         match_count);
}

void MarkdownView::ClearSelection() { html_->clearSelection(); }

bool MarkdownView::has_selection() const {
  return !html_->selectedText().isEmpty();
}

bool MarkdownView::ExportHtml(const QString& html_path, QString* error) const {
  auto fail = [error](const QString& message) {
    if (error != nullptr) {
      *error = message;
    }
    return false;
  };
  if (rendering_) {
    return fail(QStringLiteral("The document is still rendering"));
  }
  if (!has_committed_ || committed_html_.isEmpty()) {
    return fail(QStringLiteral("No document to export"));
  }
  if (html_path.isEmpty()) {
    return fail(QStringLiteral("The export path is empty"));
  }

  const QFileInfo html_info(html_path);
  const QDir target_dir = html_info.absoluteDir();
  const QString base_name = html_info.completeBaseName().isEmpty()
                                ? QStringLiteral("document")
                                : html_info.completeBaseName();
  const QString asset_dir_name = base_name + QStringLiteral("_files");
  const QString asset_dir_path = target_dir.filePath(asset_dir_name);
  const bool asset_dir_existed = QDir(asset_dir_path).exists();
  bool asset_dir_created = false;
  bool fatal_asset = false;
  QHash<QByteArray, QString> written;
  QHash<QString, QString> resolved;

  auto fail_cleaning = [&](const QString& message) {
    if (asset_dir_created && !asset_dir_existed) {
      QDir(asset_dir_path).removeRecursively();
    }
    return fail(message);
  };

  auto write_asset = [&](const QByteArray& bytes, const QString& prefix,
                         const QString& extension) -> QString {
    if (bytes.isEmpty()) {
      return QString();
    }
    const QByteArray digest =
        QCryptographicHash::hash(bytes, QCryptographicHash::Sha256)
            .toHex()
            .left(16);
    if (const auto it = written.constFind(digest); it != written.constEnd()) {
      return it.value();
    }
    const QString file_name =
        prefix + QString::fromLatin1(digest) + QLatin1Char('.') + extension;
    if (!asset_dir_created) {
      if (!QDir().mkpath(asset_dir_path)) {
        return QString();
      }
      asset_dir_created = true;
    }
    QFile file(QDir(asset_dir_path).filePath(file_name));
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size()) {
      return QString();
    }
    const QString relative =
        QString::fromLatin1(QUrl::toPercentEncoding(asset_dir_name)) +
        QLatin1Char('/') + file_name;
    written.insert(digest, relative);
    return relative;
  };

  const auto relative_for_src = [&](const QString& src) -> QString {
    const auto cached = resolved.constFind(src);
    if (cached != resolved.constEnd()) {
      return cached.value();
    }
    QString relative;
    const QUrl url = ResolveImageUrl(src, committed_base_dir_);
    if (url.scheme() == QLatin1String("mj")) {
      const QString token = QString::fromLatin1(url.toEncoded());
      const PinnedImage pinned = document_pixmaps_.value(token);
      // Write the PNG the worker encoded. An image without one is re-encoded
      // from its pixmap.
      const QByteArray png = !pinned.png_bytes.isEmpty()
                                 ? pinned.png_bytes
                                 : PixmapToPng(pinned.pixmap);
      if (png.isEmpty()) {
        fatal_asset = true;
        return QString();
      }
      const bool formula = token.startsWith(QLatin1String("mj:f/"));
      relative = write_asset(
          png,
          formula ? QStringLiteral("formula-") : QStringLiteral("mermaid-"),
          QStringLiteral("png"));
      if (relative.isEmpty()) {
        fatal_asset = true;
        return QString();
      }
    } else if (url.scheme() == QLatin1String("data")) {
      const QByteArray png = DecodeDataUriImage(url);
      if (!png.isEmpty()) {
        relative =
            write_asset(png, QStringLiteral("image-"), QStringLiteral("png"));
      }
    } else if (url.isLocalFile()) {
      const QByteArray bytes = ReadResourceForUrl(url, committed_base_dir_);
      if (!bytes.isEmpty()) {
        relative = write_asset(bytes, QStringLiteral("image-"),
                               ExportImageExtension(url));
      }
    }
    resolved.insert(src, relative);
    return relative;
  };

  static const QRegularExpression kImgSrc(
      QStringLiteral("(<img\\b[^>]*?\\bsrc\\s*=\\s*)([\"'])(.*?)(\\2)"),
      QRegularExpression::CaseInsensitiveOption |
          QRegularExpression::DotMatchesEverythingOption);
  QString output;
  output.reserve(committed_html_.size());
  int last = 0;
  QRegularExpressionMatchIterator matches =
      kImgSrc.globalMatch(committed_html_);
  while (matches.hasNext()) {
    const QRegularExpressionMatch match = matches.next();
    output += committed_html_.mid(last, match.capturedStart() - last);
    const QString src = match.captured(3);
    const QString relative = relative_for_src(src);
    if (fatal_asset) {
      return fail_cleaning(
          QStringLiteral("Failed to write formula/Mermaid images"));
    }
    if (relative.isEmpty()) {
      output += match.captured(0);
    } else {
      output += match.captured(1) + match.captured(2) +
                relative.toHtmlEscaped() + match.captured(4);
    }
    last = match.capturedEnd();
  }
  output += committed_html_.mid(last);

  QSaveFile file(html_path);
  const QByteArray utf8 = output.toUtf8();
  if (!file.open(QIODevice::WriteOnly) || file.write(utf8) != utf8.size() ||
      !file.commit()) {
    return fail_cleaning(QStringLiteral("Failed to write the HTML file"));
  }
  return true;
}

QPixmap MarkdownView::ImagePixmap(const QUrl& url) const {
  if (url.scheme() == QLatin1String("mj")) {
    return document_pixmaps_.value(QString::fromLatin1(url.toEncoded())).pixmap;
  }
  QByteArray bytes;
  if (url.scheme() == QLatin1String("data")) {
    bytes = DecodeDataUriImage(url);
  } else if (url.isLocalFile()) {
    bytes = ReadResourceForUrl(url, committed_base_dir_);
  }
  if (bytes.isEmpty()) {
    return QPixmap();
  }
  QPixmap pixmap;
  return pixmap.loadFromData(bytes) ? pixmap : QPixmap();
}

std::optional<MarkdownImageInfo> MarkdownView::ImageInfo(
    const QUrl& url) const {
  if (url.scheme() != QLatin1String("mj")) {
    return std::nullopt;
  }
  const auto it = image_info_.constFind(QString::fromLatin1(url.toEncoded()));
  if (it == image_info_.constEnd()) {
    return std::nullopt;
  }
  return it.value();
}

QVector<QUrl> MarkdownView::GeneratedImageUrls() const {
  QVector<QUrl> urls;
  urls.reserve(image_info_.size());
  for (auto it = image_info_.constBegin(); it != image_info_.constEnd(); ++it) {
    urls.append(QUrl(it.key()));
  }
  return urls;
}

void MarkdownView::Print(QPrinter* printer) {
  if (printer == nullptr || rendering_) {
    return;
  }
  html_->print(printer);
}

MarkdownRenderContext& MarkdownView::render_context() { return *context_; }

const MarkdownRenderContext& MarkdownView::render_context() const {
  return *context_;
}

void MarkdownView::SetPersistentRenderCacheEnabled(bool enabled) {
  MarkdownRenderContextOptions options = context_->options();
  if (options.persistent_cache_enabled == enabled) {
    return;
  }
  options.persistent_cache_enabled = enabled;
  context_->SetOptions(options);
}

bool MarkdownView::persistent_render_cache_enabled() const {
  return context_->options().persistent_cache_enabled;
}

void MarkdownView::SetRenderCacheDirectory(const QString& dir) {
  MarkdownRenderContextOptions options = context_->options();
  if (options.cache_directory == dir) {
    return;
  }
  options.cache_directory = dir;
  context_->SetOptions(options);
}

void MarkdownView::ClearPersistentRenderCache() {
  ClearRenderCacheDirectory(MakeRenderCacheRootConfig(context_->options()));
}

void MarkdownView::SetCodeLineNumbers(bool enabled) {
  if (code_line_numbers_ == enabled) {
    return;
  }
  code_line_numbers_ = enabled;
  ReapplyDocument();
}

void MarkdownView::SetFormulaRenderingEnabled(bool enabled) {
  if (formula_rendering_enabled_ == enabled) {
    return;
  }
  formula_rendering_enabled_ = enabled;
  ReapplyDocument();
}

void MarkdownView::SetMermaidRenderingEnabled(bool enabled) {
  if (mermaid_rendering_enabled_ == enabled) {
    return;
  }
  mermaid_rendering_enabled_ = enabled;
  ReapplyDocument();
}

void MarkdownView::SetMermaidBackend(MarkdownMermaidBackend backend) {
  if (mermaid_backend_ == backend) {
    return;
  }
  mermaid_backend_ = backend;
  ReapplyDocument();
}

void MarkdownView::SetFormulaBackend(MarkdownFormulaBackend backend) {
  if (formula_backend_ == backend) {
    return;
  }
  formula_backend_ = backend;
  ReapplyDocument();
}

void MarkdownView::SetAdmonitionMode(MarkdownAdmonitionMode mode) {
  if (admonition_mode_ == mode) {
    return;
  }
  admonition_mode_ = mode;
  ReapplyDocument();
}

void MarkdownView::SetDocumentFonts(const MarkdownFonts& fonts) {
  const MarkdownFonts normalized = NormalizeMarkdownFonts(fonts);
  if (fonts_ == normalized) {
    return;
  }
  fonts_ = normalized;
  ReapplyDocument();
}

void MarkdownView::SetTheme(MarkdownTheme theme) {
  if (theme_ == theme) {
    return;
  }
  // With complete host CSS for the theme, the environment override is not used
  // and there is nothing to warn about.
  if (theme != MarkdownTheme::Light && !CssOverridePath().isEmpty() &&
      theme_style_sheets_[ThemeIndex(theme)].isEmpty()) {
    WarnThemeCssMismatch();
  }
  theme_ = theme;
  html_->setSearchHighlightColor(SearchHighlightColor(theme));
  ReapplyDocument();
}

void MarkdownView::SetThemeStyleSheet(MarkdownTheme theme, const QString& css) {
  const int index = ThemeIndex(theme);
  if (theme_style_sheets_[index] == css) {
    return;
  }
  theme_style_sheets_[index] = css;
  if (theme_ == theme) {
    ReapplyDocument();
  }
}

void MarkdownView::AppendThemeStyleSheet(MarkdownTheme theme,
                                         const QString& css) {
  const int index = ThemeIndex(theme);
  if (theme_style_sheet_appends_[index] == css) {
    return;
  }
  theme_style_sheet_appends_[index] = css;
  if (theme_ == theme) {
    ReapplyDocument();
  }
}

QString MarkdownView::CssForTheme(MarkdownTheme theme) const {
  const QString& custom = theme_style_sheets_[ThemeIndex(theme)];
  QString css = custom.isEmpty() ? LoadDefaultCss(theme) : custom;
  // Document fonts come after the host's append layer: they are the
  // viewer's explicit choice and must win over any stylesheet default.
  for (const QString& layer : {theme_style_sheet_appends_[ThemeIndex(theme)],
                               MarkdownFontsCss(fonts_)}) {
    if (layer.isEmpty()) {
      continue;
    }
    if (!css.isEmpty() && !css.endsWith(QLatin1Char('\n'))) {
      css += QLatin1Char('\n');
    }
    css += layer;
  }
  return css;
}

void MarkdownView::SetPageBackground(const QColor& color) {
  if (page_background_set_ && page_background_ == color) {
    return;
  }
  page_background_ = color;
  page_background_set_ = true;
  ApplyPageBackground();
}

void MarkdownView::ApplyPageBackground() {
  if (html_ == nullptr) {
    return;
  }
  const bool transparent = page_background_.alpha() == 0;
  auto apply = [&](QWidget* widget) {
    if (widget == nullptr) {
      return;
    }
    QPalette palette = widget->palette();
    palette.setColor(QPalette::Base, page_background_);
    palette.setColor(QPalette::Window, page_background_);
    widget->setPalette(palette);
    widget->setAutoFillBackground(!transparent);
    widget->setAttribute(Qt::WA_TranslucentBackground, transparent);
  };
  apply(this);
  apply(html_);
  apply(html_->viewport());
}

MarkdownRendererStatus MarkdownView::renderer_status() const {
  MarkdownRendererStatus status = context_->status();
  status.highlighter = highlight_engine_status_;
  status.formula = formula_engine_status_;
  status.mermaid = mermaid_engine_status_;
  return status;
}

void MarkdownView::ResetRendererStats() {
  context_->ResetStats();
  render_history_ = MarkdownRenderHistory();
}

void MarkdownView::SetDiagnostics(const MarkdownDiagnostics& diagnostics) {
  context_->SetDiagnostics(diagnostics);
}

MarkdownDiagnostics MarkdownView::diagnostics() const {
  return context_->diagnostics();
}

void MarkdownView::ReapplyDocument() {
  // Themes and switches must also work before the first commit; markdown_ then
  // holds the pending content.
  if (!has_document() && !rendering_) {
    return;
  }
  ApplyDocument(true, false);
}

void MarkdownView::ApplyDocument(bool preserve_scroll,
                                 bool notify_document_reloaded) {
  ++render_history_.requests_started;
  if (active_request_id_ != 0) {
    ++render_history_.requests_cancelled;
    if (core_job_) {
      core_job_->Cancel();
    }
  }
  request_clock_.start();
  pending_timings_ = MarkdownRenderTimings();
  const quint64 request_id = ++render_request_id_;
  active_request_id_ = request_id;
  rendering_ = true;
  pending_notify_reload_ = notify_document_reloaded;
  pending_notify_viewport_ = preserve_scroll;
  pending_scroll_ =
      preserve_scroll ? std::optional<int>(html_->verticalScrollBar()->value())
                      : std::nullopt;
  pending_core_result_.reset();
  pending_core_prepared_.reset();
  pending_total_ = 0;
  pending_completed_ = 0;
  pending_in_flight_ = 0;
  // Parse and dispatch in the event loop, so the host can connect to
  // renderFinished after SetContent returns.
  QTimer::singleShot(0, this, [this, request_id]() {
    if (request_id != active_request_id_) {
      return;
    }
    StartRender(request_id);
  });
}

void MarkdownView::StartRender(quint64 request_id) {
  if (request_id != active_request_id_ || !rendering_) {
    return;
  }

  const QColor formula_color = ThemeFormulaColor(theme_);
  MdRenderOptions options;
  options.theme =
      theme_ == MarkdownTheme::Dark ? MdTheme::Dark : MdTheme::Light;
  options.formula = formula_rendering_enabled_;
  options.mermaid = mermaid_rendering_enabled_;
  options.code_line_numbers = code_line_numbers_;
  options.admonition_mode = admonition_mode_ == MarkdownAdmonitionMode::kGithub
                                ? MdAdmonitionMode::kGithub
                                : MdAdmonitionMode::kMpe;
  switch (mermaid_backend_) {
    case MarkdownMermaidBackend::kNative:
      options.mermaid_backend = MdMermaidBackend::kNative;
      break;
    case MarkdownMermaidBackend::kQuickjs:
      options.mermaid_backend = MdMermaidBackend::kQuickjs;
      break;
    default:
      options.mermaid_backend = MdMermaidBackend::kAuto;
      break;
  }
  switch (formula_backend_) {
    case MarkdownFormulaBackend::kNative:
      options.formula_backend = MdFormulaBackend::kNative;
      break;
    case MarkdownFormulaBackend::kQuickjs:
      options.formula_backend = MdFormulaBackend::kQuickjs;
      break;
    default:
      options.formula_backend = MdFormulaBackend::kAuto;
      break;
  }
  options.formula_color = ToMdColor(formula_color);
  options.body_font = ToMdBodyFont(fonts_);
  const QString font_key = BodyFontKey(options.body_font);

  MarkdownRenderContextState& state =
      MarkdownRenderContextAccess::State(*context_);
  const RenderCacheConfig formula_config =
      MakeRenderCacheConfig(state.options, QStringLiteral("formula"));
  const RenderCacheConfig mermaid_config =
      MakeRenderCacheConfig(state.options, QStringLiteral("mermaid"));

  pending_total_ = 0;
  pending_completed_ = 0;
  pending_in_flight_ = 0;
  emit renderProgress(request_id, 0, 0, 0);

  QPointer<MarkdownView> self(this);
  const MarkdownTheme theme = theme_;
  const MarkdownFormulaBackend formula_backend = formula_backend_;
  const MarkdownMermaidBackend mermaid_backend = mermaid_backend_;
  const std::string markdown = markdown_.toUtf8().toStdString();
  const QString base_dir = base_dir_;
  std::shared_ptr<MdRenderJob> job = CorePipeline().RenderAsync(
      markdown, options,
      [self, request_id](int completed, int total, int in_flight) {
        if (self.isNull()) {
          return;
        }
        QMetaObject::invokeMethod(
            self.data(),
            [self, request_id, completed, total, in_flight] {
              if (self.isNull() || request_id != self->active_request_id_ ||
                  !self->rendering_) {
                return;
              }
              self->pending_total_ = total;
              self->pending_completed_ = completed;
              self->pending_in_flight_ = in_flight;
              emit self->renderProgress(request_id, completed, total,
                                        in_flight);
            },
            Qt::QueuedConnection);
      });
  core_job_ = job;

  // The core job owns its own coordinator thread; this thread only waits and
  // rasterizes SVG assets (QImage work is safe off the GUI thread).
  std::thread([self, request_id, job, theme, formula_color, formula_backend,
               mermaid_backend, formula_config, mermaid_config, font_key,
               base_dir]() {
    auto result = std::make_shared<MdHtmlResult>(job->Wait());
    auto prepared = std::make_shared<MdViewCorePrepared>();
    PrepareCoreAssets(*result, theme, formula_color, formula_backend,
                      mermaid_backend, formula_config, mermaid_config, font_key,
                      base_dir, prepared.get());
    if (self.isNull()) {
      return;
    }
    QMetaObject::invokeMethod(
        self.data(),
        [self, request_id, result, prepared] {
          if (!self.isNull()) {
            self->OnCoreRenderFinished(request_id, result, prepared);
          }
        },
        Qt::QueuedConnection);
  }).detach();
}

void MarkdownView::OnCoreRenderFinished(
    quint64 request_id, std::shared_ptr<MdHtmlResult> result,
    std::shared_ptr<MdViewCorePrepared> prepared) {
  if (request_id != active_request_id_ || !rendering_) {
    ++render_history_.stale_results;
    return;
  }
  if (result->cancelled) {
    return;
  }
  core_job_.reset();
  pending_core_result_ = std::move(result);
  pending_core_prepared_ = std::move(prepared);

  const MdRenderStats& stats = pending_core_result_->stats;
  pending_timings_.parse_ms = stats.parse_ms;
  pending_timings_.collect_ms = stats.collect_ms;
  pending_timings_.worker_ms = stats.worker_ms;
  pending_timings_.worker_max_ms = 0;
  pending_timings_.assemble_ms = stats.assemble_ms;

  MarkdownRenderContextState& state =
      MarkdownRenderContextAccess::State(*context_);
  const int highlight_tasks =
      qMax(0, stats.worker_tasks - stats.formulas - stats.mermaid_blocks);
  state.highlight_stats.renders += highlight_tasks;
  state.formula_stats.renders +=
      qMax(0, stats.formulas - pending_core_prepared_->formula_disk_hits);
  state.mermaid_stats.renders +=
      qMax(0, stats.mermaid_blocks - pending_core_prepared_->mermaid_disk_hits);
  state.formula_stats.disk_cache_hits +=
      pending_core_prepared_->formula_disk_hits;
  state.mermaid_stats.disk_cache_hits +=
      pending_core_prepared_->mermaid_disk_hits;
  state.formula_stats.failures += pending_core_prepared_->formula_failures;
  state.mermaid_stats.failures += pending_core_prepared_->mermaid_failures;
  state.image_stats.image_cache_misses += pending_core_prepared_->assets.size();
  state.image_stats.image_cache_hits += pending_core_prepared_->disk_hits;
  if (stats.worker_tasks > 0) {
    highlight_engine_status_.loaded = true;
  }
  if (stats.formulas > 0) {
    formula_engine_status_.loaded = true;
  }
  if (stats.mermaid_blocks > 0) {
    mermaid_engine_status_.loaded = true;
  }

  CommitRender(request_id);
}

void MarkdownView::CommitRender(quint64 request_id) {
  if (request_id != active_request_id_ || !rendering_ ||
      pending_core_result_ == nullptr || pending_core_prepared_ == nullptr) {
    return;
  }
  const MdHtmlResult& result = *pending_core_result_;

  QHash<QString, QString> code_blocks;
  for (const MdCodeBlock& block : result.code_blocks) {
    code_blocks.insert(QString::number(block.index),
                       QString::fromStdString(block.code));
  }
  QHash<QString, QString> heading_ids;
  QVector<MarkdownHeading> outline;
  for (const MdHeading& heading : result.outline) {
    MarkdownHeading converted;
    converted.level = heading.level;
    converted.text = QString::fromStdString(heading.text);
    converted.anchor = QString::fromStdString(heading.anchor);
    outline.append(converted);
    heading_ids.insert(converted.anchor, QString::fromStdString(heading.id));
  }
  QVector<MarkdownBlock> blocks;
  blocks.reserve(static_cast<int>(result.document_blocks.size()));
  for (const MdBlock& block : result.document_blocks) {
    MarkdownBlock converted;
    converted.kind = static_cast<MarkdownBlockKind>(block.kind);
    converted.ordinal = block.ordinal;
    converted.parent = block.parent;
    converted.section = block.section;
    converted.level = block.level;
    converted.admonition =
        static_cast<MarkdownAdmonitionKind>(block.admonition);
    converted.mermaid_kind =
        static_cast<MarkdownMermaidDiagram>(block.mermaid_kind);
    converted.inline_flags = block.inline_flags;
    converted.children = block.children;
    converted.language = QString::fromStdString(block.language);
    blocks.append(converted);
  }
  QHash<QString, PinnedImage> pixmaps;
  QHash<QString, MarkdownImageInfo> image_info;
  for (const MdViewPreparedAsset& asset : pending_core_prepared_->assets) {
    pixmaps.insert(asset.token,
                   PinnedImage{QPixmap::fromImage(asset.image), asset.png});
    image_info.insert(asset.token, asset.info);
  }

  const QString final_html =
      WrapDocument(pending_core_prepared_->body_html, CssForTheme(theme_));
  const QVector<QUrl> failed_images = pending_core_prepared_->failed_images;
  // Nothing replaced: share the export string instead of a second copy.
  const QString view_html =
      failed_images.isEmpty()
          ? final_html
          : WrapDocument(pending_core_prepared_->view_body_html,
                         CssForTheme(theme_));

  document_stats_.source_chars = markdown_.size();
  document_stats_.html_chars = final_html.size();
  document_stats_.headings = outline.size();
  document_stats_.code_blocks = result.code_blocks.size();
  document_stats_.formulas = result.stats.formulas;
  document_stats_.mermaid_blocks = result.stats.mermaid_blocks;

  const MarkdownDiagnostics diagnostics = context_->diagnostics();
  if (diagnostics.trace) {
    TraceRender(diagnostics,
                QStringLiteral("render %1: source=%2 chars, html=%3 chars")
                    .arg(request_id)
                    .arg(markdown_.size())
                    .arg(final_html.size()));
  }
  if (DumpEnabled(diagnostics, QStringLiteral("apply/source.md"))) {
    const int index = ++dump_apply_index_;
    DumpRenderArtifact(diagnostics,
                       QStringLiteral("apply/%1-source.md").arg(index),
                       markdown_.toUtf8());
    DumpRenderArtifact(diagnostics,
                       QStringLiteral("apply/%1-final.html").arg(index),
                       final_html.toUtf8());
  }

  // setUrl must come before setHtml, which renders at once: in the other order
  // the first frame resolves relative images and links against the wrong base.
  html_->setUrl(BaseUrlForDir(base_dir_));
  code_blocks_ = std::move(code_blocks);
  heading_ids_ = std::move(heading_ids);
  outline_ = std::move(outline);
  blocks_ = std::move(blocks);
  document_pixmaps_ = std::move(pixmaps);
  image_info_ = std::move(image_info);
  committed_file_ = current_file_;
  committed_base_dir_ = base_dir_;
  committed_markdown_ = markdown_;
  committed_html_ = final_html;
  committed_view_html_ = view_html;
  has_committed_ = !markdown_.isEmpty() || !current_file_.isEmpty();
  placeholder_visible_ = false;
  placeholder_scroll_ = 0;
  zoom_timer_->stop();
  html_->setZoomFactorWithoutRender(zoom_);
  QElapsedTimer layout_clock;
  layout_clock.start();
  html_->setHtml(view_html);
  pending_timings_.layout_ms = layout_clock.elapsed();
  if (pending_scroll_.has_value()) {
    html_->verticalScrollBar()->setValue(*pending_scroll_);
  }
  const int scroll = html_->verticalScrollBar()->value();
  pending_timings_.total_ms =
      request_clock_.isValid() ? request_clock_.elapsed() : 0;
  last_render_timings_ = pending_timings_;
  ++render_history_.requests_finished;
  InvalidateAnchorYCache();
  rendering_ = false;
  active_request_id_ = 0;
  pending_core_result_.reset();
  pending_core_prepared_.reset();
  pending_total_ = 0;
  pending_completed_ = 0;
  pending_in_flight_ = 0;
  const bool notify_reload = pending_notify_reload_;
  const bool notify_viewport = pending_notify_viewport_;
  pending_notify_reload_ = false;
  pending_notify_viewport_ = false;
  pending_scroll_.reset();

  const QPointer<MarkdownView> guard(this);
  emit outlineChanged();
  if (guard.isNull()) {
    return;
  }
  emit renderStatusChanged();
  if (guard.isNull()) {
    return;
  }
  emit renderFinished(request_id);
  if (guard.isNull()) {
    return;
  }
  if (notify_reload) {
    emit documentReloaded();
    if (guard.isNull()) {
      return;
    }
  }
  if (notify_viewport) {
    emit viewportScrolled(scroll);
    if (guard.isNull()) {
      return;
    }
  }
  // Replaced images never reach the resource callback, so report them here.
  for (const QUrl& url : failed_images) {
    emit resourceLoadFailed(url);
    if (guard.isNull()) {
      return;
    }
  }
}

void MarkdownView::CancelPendingRender() {
  if (active_request_id_ != 0) {
    ++render_history_.requests_cancelled;
    if (core_job_) {
      core_job_->Cancel();
    }
  }
  core_job_.reset();
  ++render_request_id_;
  active_request_id_ = 0;
  rendering_ = false;
  pending_notify_reload_ = false;
  pending_notify_viewport_ = false;
  pending_scroll_.reset();
  pending_core_result_.reset();
  pending_core_prepared_.reset();
  pending_total_ = 0;
  pending_completed_ = 0;
  pending_in_flight_ = 0;
  // Go back to the committed document still on screen, or the next reapply or
  // live reload would bring back the cancelled one.
  markdown_ = committed_markdown_;
  current_file_ = committed_file_;
  base_dir_ = committed_base_dir_;
  WatchCurrentFile();
  // A placeholder covers the committed document: restore the screen too.
  if (placeholder_visible_) {
    placeholder_visible_ = false;
    zoom_timer_->stop();
    html_->setZoomFactorWithoutRender(zoom_);
    html_->setUrl(BaseUrlForDir(committed_base_dir_));
    html_->setHtml(committed_view_html_);
    html_->verticalScrollBar()->setValue(placeholder_scroll_);
    placeholder_scroll_ = 0;
  }
}

void MarkdownView::ShowMessage(const QString& text) {
  // The error page is a new committed state: the old document's copy links,
  // anchors and outline must not point to a page that is gone.
  const bool had_outline = !outline_.isEmpty();
  committed_markdown_.clear();
  committed_file_.clear();
  committed_base_dir_.clear();
  committed_html_.clear();
  committed_view_html_.clear();
  has_committed_ = false;
  placeholder_visible_ = false;
  placeholder_scroll_ = 0;
  code_blocks_.clear();
  heading_ids_.clear();
  outline_.clear();
  blocks_.clear();
  document_pixmaps_.clear();
  image_info_.clear();
  InvalidateAnchorYCache();
  // The error page also goes through setHtml; apply a pending zoom first to
  // avoid laying it out twice.
  zoom_timer_->stop();
  html_->setZoomFactorWithoutRender(zoom_);
  html_->setHtml(WrapDocument(
      QStringLiteral("<p class=\"error\">%1</p>").arg(text.toHtmlEscaped()),
      CssForTheme(theme_)));
  if (had_outline) {
    emit outlineChanged();
  }
  emit renderStatusChanged();
}

void MarkdownView::ClearDocument() {
  CancelPendingRender();
  markdown_.clear();
  base_dir_.clear();
  current_file_.clear();
  // Keep the committed code_blocks_, heading_ids_, outline_ and pixmaps until
  // the next generation replaces them: the old HTML is still on screen and its
  // copy links, anchors and images must keep working.
  reload_attempts_ = 0;
  if (reload_timer_ != nullptr) {
    reload_timer_->stop();
  }
  if (settle_timer_ != nullptr) {
    settle_timer_->stop();
  }
  UnwatchAll();
}

void MarkdownView::UnwatchAll() {
  if (watcher_ == nullptr) {
    return;
  }
  if (!watcher_->files().isEmpty()) {
    watcher_->removePaths(watcher_->files());
  }
  if (!watcher_->directories().isEmpty()) {
    watcher_->removePaths(watcher_->directories());
  }
}

void MarkdownView::WatchCurrentFile() {
  if (watcher_ == nullptr) {
    return;
  }
  UnwatchAll();
  if (current_file_.isEmpty()) {
    return;
  }
  if (!watcher_->addPath(current_file_)) {
    // Without a watch (the file is missing, or the system's watch limit is
    // reached) there is no live reload. Say so instead of failing silently.
    emit loadFailed(
        current_file_,
        QStringLiteral("Cannot watch the file; live reload is off"));
    return;
  }
  // Best effort: without it, only Windows in-place saves can go unnoticed.
  watcher_->addPath(QFileInfo(current_file_).absolutePath());
}

void MarkdownView::OnFileChanged() {
  if (current_file_.isEmpty() || watcher_ == nullptr) {
    return;
  }

  // Editors often save by deleting and recreating the file, or by renaming a
  // temporary one, and the watcher then loses it. If the file is back, watch it
  // again; otherwise poll for a limited time.
  if (!watcher_->files().contains(current_file_)) {
    if (QFile::exists(current_file_)) {
      ReloadReplacedFile();
    } else if (!reload_timer_->isActive()) {
      reload_attempts_ = 0;
      reload_timer_->start();
    }
    return;
  }
  ReloadIfChanged();
}

void MarkdownView::ReloadIfChanged() {
  // If the reload cannot read the file, keep the page, so it does not go blank
  // during a save. Keep the scroll position too: jumping to the top on every
  // save makes long documents hard to read.
  QString text;
  if (!ReadMarkdownFile(current_file_, &text)) {
    emit loadFailed(
        current_file_,
        QStringLiteral("Reload failed; keeping the previous content"));
    return;
  }
  // Folder changes are mostly other files, and one save can notify twice.
  if (text == markdown_) {
    return;
  }
  markdown_ = text;
  ApplyDocument(true, true);
}

void MarkdownView::ReloadReplacedFile() {
  // The same document came back under the same path: keep caches and the
  // scroll position, unlike LoadFile, which opens a document afresh.
  WatchCurrentFile();
  ReloadIfChanged();
}

void MarkdownView::OnReloadTick() {
  if (current_file_.isEmpty()) {
    reload_timer_->stop();
    return;
  }
  if (QFile::exists(current_file_)) {
    reload_timer_->stop();
    ReloadReplacedFile();
    return;
  }
  if (++reload_attempts_ >= kReloadMaxAttempts) {
    reload_timer_->stop();
    emit loadFailed(current_file_,
                    QStringLiteral("File is gone; stopped watching it"));
  }
}
