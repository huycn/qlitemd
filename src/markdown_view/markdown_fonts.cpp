#include "markdown_fonts.h"

#include <cmath>
#include <string>

#include <QFontDatabase>
#include <QStringList>

#include "md_types.h"

static_assert(kMarkdownDefaultTextSizePx == kMdDefaultBodyFontPx,
              "the widget and the core disagree on the default text size");

namespace {

// The theme's code stack (resources/themes/*.css), kept behind a chosen
// code family.
constexpr char kCodeFamilyFallback[] =
    "\"SF Mono\", Menlo, Consolas, \"Liberation Mono\", "
    "\"DejaVu Sans Mono\", monospace";
// The theme sets 13px code on a 20px line; custom sizes keep that ratio.
constexpr double kCodeLineHeightRatio = 20.0 / 13.0;

int ValidSize(int size_px) {
  return size_px >= kMarkdownMinFontSizePx && size_px <= kMarkdownMaxFontSizePx
             ? size_px
             : 0;
}

// A family name as a quoted CSS string. Characters that could end the
// string or the declaration are dropped; real family names never use them.
QString QuotedFamily(const QString& family) {
  QString clean;
  for (const QChar c : family.trimmed()) {
    if (c != QLatin1Char('"') && c != QLatin1Char('\\') &&
        c != QLatin1Char(';') && c != QLatin1Char('{') &&
        c != QLatin1Char('}') && c != QLatin1Char('<') &&
        c != QLatin1Char('>') && c.category() != QChar::Other_Control) {
      clean.append(c);
    }
  }
  return clean.isEmpty() ? QString()
                         : QLatin1Char('"') + clean + QLatin1Char('"');
}

QString FamilyStack(const QString& family, const char* fallback) {
  const QString quoted = QuotedFamily(family);
  if (quoted.isEmpty()) {
    return QString();
  }
  return quoted + QStringLiteral(", ") + QString::fromUtf8(fallback);
}

// First installed family of a CSS stack. Generic names map to the system's
// general or fixed font, as qlitehtml does when it lays the page out.
QString ResolveStack(const char* stack) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
  const QStringList installed = QFontDatabase::families();
#else
  const QStringList installed = QFontDatabase().families();
#endif
  for (QString name : QString::fromUtf8(stack).split(QLatin1Char(','))) {
    name = name.trimmed();
    if (name.startsWith(QLatin1Char('"')) && name.endsWith(QLatin1Char('"')) &&
        name.size() >= 2) {
      name = name.mid(1, name.size() - 2);
    }
    if (name == QLatin1String("sans-serif")) {
      return QFontDatabase::systemFont(QFontDatabase::GeneralFont).family();
    }
    if (name == QLatin1String("monospace")) {
      return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    }
    if (installed.contains(name, Qt::CaseInsensitive)) {
      return name;
    }
  }
  return QString();
}

}  // namespace

MarkdownFonts NormalizeMarkdownFonts(const MarkdownFonts& fonts) {
  MarkdownFonts out = fonts;
  out.text_family = fonts.text_family.trimmed();
  out.code_family = fonts.code_family.trimmed();
  out.text_size_px = ValidSize(fonts.text_size_px);
  out.code_size_px = ValidSize(fonts.code_size_px);
  return out;
}

QString MarkdownFontsCss(const MarkdownFonts& raw) {
  const MarkdownFonts fonts = NormalizeMarkdownFonts(raw);
  QString css;
  QString body;
  const QString text_stack =
      FamilyStack(fonts.text_family, kMdDefaultBodyFontFamily);
  if (!text_stack.isEmpty()) {
    body += QStringLiteral("font-family: %1; ").arg(text_stack);
  }
  if (fonts.text_size_px > 0) {
    body += QStringLiteral("font-size: %1px; ").arg(fonts.text_size_px);
  }
  if (!body.isEmpty()) {
    css += QStringLiteral("body { %1}\n").arg(body);
  }
  const QString code_stack =
      FamilyStack(fonts.code_family, kCodeFamilyFallback);
  if (!code_stack.isEmpty()) {
    css += QStringLiteral(
               "code, pre code, .md-code td, .code-lang { "
               "font-family: %1; }\n")
               .arg(code_stack);
  }
  if (fonts.code_size_px > 0) {
    const int line_height = static_cast<int>(
        std::lround(fonts.code_size_px * kCodeLineHeightRatio));
    css += QStringLiteral(
               "pre code, .md-code td { font-size: %1px; "
               "line-height: %2px; }\n")
               .arg(fonts.code_size_px)
               .arg(line_height);
  }
  return css;
}

MdBodyFont ToMdBodyFont(const MarkdownFonts& raw) {
  const MarkdownFonts fonts = NormalizeMarkdownFonts(raw);
  MdBodyFont font;
  font.family =
      FamilyStack(fonts.text_family, kMdDefaultBodyFontFamily).toStdString();
  font.size_px =
      fonts.text_size_px > 0 ? fonts.text_size_px : kMarkdownDefaultTextSizePx;
  return font;
}

QString ResolvedDefaultTextFamily() {
  return ResolveStack(kMdDefaultBodyFontFamily);
}

QString ResolvedDefaultCodeFamily() {
  return ResolveStack(kCodeFamilyFallback);
}
