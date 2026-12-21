#include "markdown_theme.h"

#include <QtCore/qglobal.h>  // Q_INIT_RESOURCE

// Registers the qrc. Q_INIT_RESOURCE expands to an extern declaration and a
// call, and must stay in the global namespace: in an anonymous one the
// declaration gets internal linkage and the linker cannot find rcc's function.
// The qrc name appears only here.
void EnsureThemeResources() { Q_INIT_RESOURCE(markdown_res); }

namespace {

const char* const kThemeCss[kMarkdownThemeCount] = {
    ":/markdown/themes/light.css",
    ":/markdown/themes/dark.css",
};

}  // namespace

// A new theme without a case here would silently become Light. The build fails
// when the enum and kMarkdownThemeCount differ, so the tables get updated.
static_assert(static_cast<int>(MarkdownTheme::Dark) + 1 == kMarkdownThemeCount,
              "update kMarkdownThemeCount, ThemeIndex and the theme tables");

int ThemeIndex(MarkdownTheme theme) {
  switch (theme) {
    case MarkdownTheme::Light:
      return 0;
    case MarkdownTheme::Dark:
      return 1;
  }
  return 0;
}

QString ThemeCssResource(MarkdownTheme theme) {
  // All theme styles come from qrc; make sure it is registered. Idempotent.
  EnsureThemeResources();
  return QString::fromLatin1(kThemeCss[ThemeIndex(theme)]);
}

QColor ThemeFormulaColor(MarkdownTheme theme) {
  switch (theme) {
    case MarkdownTheme::Light:
      return QColor(0x24, 0x29, 0x2e);
    case MarkdownTheme::Dark:
      // Matches the dark theme's body text (dark.css), so formulas do not
      // stand out brighter than the prose around them.
      return QColor(0xc9, 0xd1, 0xd9);
  }
  return QColor(0x24, 0x29, 0x2e);
}
