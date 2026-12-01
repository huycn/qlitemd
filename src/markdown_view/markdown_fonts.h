#ifndef FILE_MARKDOWN_MARKDOWN_FONTS_H_
#define FILE_MARKDOWN_MARKDOWN_FONTS_H_

#include <QString>

#include "markdown_types.h"

// Defined by the core (md_types.h); hosts that only edit settings do not
// need the core headers.
struct MdBodyFont;

// Theme defaults that MarkdownFonts leaves in place; resources/themes/*.css
// states the same values.
constexpr int kMarkdownDefaultTextSizePx = 15;
constexpr int kMarkdownDefaultCodeSizePx = 13;
// Sizes the settings accept; anything else falls back to the default.
constexpr int kMarkdownMinFontSizePx = 6;
constexpr int kMarkdownMaxFontSizePx = 72;

// |fonts| with out-of-range sizes reset to 0 (the theme default).
MarkdownFonts NormalizeMarkdownFonts(const MarkdownFonts& fonts);

// CSS appended after the theme to apply |fonts|. Empty when every field is
// the default, so the theme stays untouched. A chosen family goes first and
// the theme's stack stays behind it, in case the font is uninstalled later.
QString MarkdownFontsCss(const MarkdownFonts& fonts);

// The body font the core sizes formulas and diagram labels from.
MdBodyFont ToMdBodyFont(const MarkdownFonts& fonts);

// The installed family the theme's text or code stack resolves to on this
// machine: what an empty family in MarkdownFonts looks like. For settings
// UIs; needs a QGuiApplication.
QString ResolvedDefaultTextFamily();
QString ResolvedDefaultCodeFamily();

#endif  // FILE_MARKDOWN_MARKDOWN_FONTS_H_
