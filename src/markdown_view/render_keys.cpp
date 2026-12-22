#include "render_keys.h"

#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>

#include "md_types.h"
#include "qt_md_font_metrics.h"

namespace {

QString FormulaBackendToken(MarkdownFormulaBackend backend) {
  switch (backend) {
    case MarkdownFormulaBackend::kNative:
      return QStringLiteral("ratex");
    case MarkdownFormulaBackend::kQuickjs:
      return QStringLiteral("quickjs");
    case MarkdownFormulaBackend::kAuto:
      break;
  }
  return QStringLiteral("auto");
}

QString MermaidBackendToken(MarkdownMermaidBackend backend) {
  switch (backend) {
    case MarkdownMermaidBackend::kNative:
      return QStringLiteral("merman");
    case MarkdownMermaidBackend::kQuickjs:
      return QStringLiteral("quickjs");
    case MarkdownMermaidBackend::kAuto:
      break;
  }
  return QStringLiteral("auto");
}

// Keep in sync with 3rdparty/ratex/VERSION.md and 3rdparty/merman/VERSION.md,
// so an engine upgrade invalidates the cached PNGs.
QString FormulaNativeVersion() {
#if defined(QLITEMD_MDHTML_FORMULA_RATEX)
  return QStringLiteral("ratex-0.1.16");
#else
  return QStringLiteral("no-ratex");
#endif
}

#if defined(QLITEMD_MDHTML_MERMAID_MERMAN)
QString MermanVersion() { return QStringLiteral("merman-0.13.1"); }
#endif

// Family plus key metrics at 16px: a font update or a different fallback
// changes it, without needing the font file's path.
QString FontFingerprint() {
  // QFontMetricsF needs the application. Do not cache this placeholder.
  if (qGuiApp == nullptr) {
    return QStringLiteral("no-gui");
  }
  static const QString fingerprint = [] {
    const QString family = MermaidFontFamily();
    QFont font(family.isEmpty() ? QStringLiteral("sans-serif") : family);
    font.setPixelSize(16);
    const QFontMetricsF metrics(font);
    return QStringLiteral("%1:%2:%3:%4")
        .arg(family)
        .arg(qRound(metrics.ascent() * 100.0))
        .arg(qRound(metrics.descent() * 100.0))
        .arg(qRound(metrics.horizontalAdvance(QStringLiteral("中A")) * 100.0));
  }();
  return fingerprint;
}

}  // namespace

QString FormulaRenderKey(const QString& tex, bool display, const QColor& color,
                         MarkdownFormulaBackend backend) {
  const QString variant =
      color.isValid() ? color.name() : QStringLiteral("legacy");
  return (display ? QStringLiteral("D") : QStringLiteral("I")) + variant +
         QLatin1Char('|') + FormulaNativeVersion() + QLatin1Char('|') +
         FormulaBackendToken(backend) + QLatin1Char('|') + tex.trimmed();
}

QString MermaidFontFamily() {
  static const QString family = PickCjkFamily();
  return family;
}

QString MermaidRenderVariant(MarkdownTheme theme,
                             MarkdownMermaidBackend backend) {
  QString variant = theme == MarkdownTheme::Dark ? QStringLiteral("dark")
                                                 : QStringLiteral("default");
  variant += QLatin1Char('|') + FontFingerprint();
#if defined(QLITEMD_MDHTML_MERMAID_MERMAN)
  variant += QLatin1Char('|') + MermanVersion();
#endif
  variant += QLatin1Char('|') + MermaidBackendToken(backend);
  variant += QStringLiteral("|fs") + QString::number(kMdDefaultBodyFontPx);
  return variant;
}

QString MermaidRenderKey(const QString& code, MarkdownTheme theme,
                         MarkdownMermaidBackend backend) {
  return MermaidRenderVariant(theme, backend) + QLatin1Char('|') + code;
}
