#ifndef FILE_MARKDOWN_MARKDOWN_THEME_H_
#define FILE_MARKDOWN_MARKDOWN_THEME_H_

#include <QColor>
#include <QString>

#include "markdown_types.h"

// Number of themes. A new enum value also needs ThemeIndex, ThemeCssResource
// and a formula colour; a static_assert in markdown_theme.cpp checks the count.
constexpr int kMarkdownThemeCount = 2;

// Enum to a compact index (0..kMarkdownThemeCount-1) for per-theme tables.
int ThemeIndex(MarkdownTheme theme);

// Theme to its stylesheet in qrc (aliases in markdown_res.qrc). MD_MARKDOWN_CSS
// bypasses this path.
QString ThemeCssResource(MarkdownTheme theme);

// Foreground colour of formula SVGs; it replaces MathJax's currentColor. It is
// part of the formula cache key, so the themes need different colours.
QColor ThemeFormulaColor(MarkdownTheme theme);

#endif  // FILE_MARKDOWN_MARKDOWN_THEME_H_
