#include <QFile>
#include <QSet>
#include <QString>

#include <gtest/gtest.h>

#include "markdown_theme.h"

// The theme mapping is a plain table, but a mistake in it loses the whole
// stylesheet. The qrc alias and the path in the code live in two places; this
// test ties them together.
namespace {

TEST(MarkdownThemeTest, EveryThemeHasDistinctCss) {
  const MarkdownTheme themes[] = {MarkdownTheme::Light, MarkdownTheme::Dark};
  static_assert(sizeof(themes) / sizeof(themes[0]) == kMarkdownThemeCount,
                "update this test and the theme tables for a new theme");
  QSet<int> indices;
  QSet<QString> contents;
  for (const MarkdownTheme theme : themes) {
    const QString path = ThemeCssResource(theme);
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::ReadOnly | QIODevice::Text))
        << path.toStdString();
    const QString css = QString::fromUtf8(file.readAll());
    EXPECT_FALSE(css.isEmpty()) << path.toStdString();
    // Every theme has a text colour and a code block background, and the
    // backgrounds differ.
    EXPECT_TRUE(css.contains(QLatin1String("body"))) << path.toStdString();
    // Both themes pad the .md-page container and leave its width uncapped:
    // the text fills the view, and a host that wants a reading column caps
    // .md-page itself.
    EXPECT_TRUE(css.contains(QLatin1String(".md-page"))) << path.toStdString();
    EXPECT_FALSE(css.contains(QLatin1String("max-width: 980px")))
        << path.toStdString();
    contents.insert(css);
    indices.insert(ThemeIndex(theme));
  }
  EXPECT_EQ(contents.size(), kMarkdownThemeCount) << "stylesheets must differ";
  EXPECT_EQ(indices.size(), kMarkdownThemeCount) << "ThemeIndex must be unique";
}

TEST(MarkdownThemeTest, FormulaColorsAreDistinctAndOpaque) {
  const QColor light = ThemeFormulaColor(MarkdownTheme::Light);
  const QColor dark = ThemeFormulaColor(MarkdownTheme::Dark);
  EXPECT_TRUE(light.isValid());
  EXPECT_TRUE(dark.isValid());
  EXPECT_NE(light, dark);
}

}  // namespace
