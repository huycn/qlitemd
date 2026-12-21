#ifndef FILE_MARKDOWN_RENDER_KEYS_H_
#define FILE_MARKDOWN_RENDER_KEYS_H_

#include <QColor>
#include <QString>

#include "markdown_types.h"

// Keys for formula and Mermaid images. A key is hashed into the image token
// and the disk cache entry, so everything that changes the picture has to be
// part of it: engine versions, the requested backend, colour, theme and font.

// |tex| is trimmed: surrounding space does not change a formula.
QString FormulaRenderKey(
    const QString& tex, bool display, const QColor& color,
    MarkdownFormulaBackend backend = MarkdownFormulaBackend::kAuto);

QString MermaidRenderKey(
    const QString& code, MarkdownTheme theme,
    MarkdownMermaidBackend backend = MarkdownMermaidBackend::kAuto);
// The key without the source; the disk cache takes it separately.
QString MermaidRenderVariant(
    MarkdownTheme theme,
    MarkdownMermaidBackend backend = MarkdownMermaidBackend::kAuto);

// A CJK-capable family for rasterizing diagrams, or empty when none is
// installed. First call must be on the GUI thread, after QGuiApplication.
QString MermaidFontFamily();

#endif  // FILE_MARKDOWN_RENDER_KEYS_H_
