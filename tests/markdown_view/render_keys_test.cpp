#include "render_keys.h"

#include <QColor>
#include <QString>

#include <gtest/gtest.h>

namespace {

// Image tokens and cached PNGs are looked up by these keys: anything that
// changes the picture must change the key.
TEST(RenderKeysTest, FormulaKeySeparatesInputs) {
  const QString tex = QStringLiteral("x^2");
  const QString key = FormulaRenderKey(tex, false, QColor(Qt::black));
  EXPECT_EQ(key,
            FormulaRenderKey(QStringLiteral(" x^2 "), false, QColor(Qt::black)))
      << "surrounding space does not change a formula";
  EXPECT_NE(key, FormulaRenderKey(tex, true, QColor(Qt::black)));
  EXPECT_NE(key, FormulaRenderKey(tex, false, QColor(Qt::white)));
  EXPECT_NE(key, FormulaRenderKey(tex, false, QColor(Qt::black),
                                  MarkdownFormulaBackend::kQuickjs));
}

TEST(RenderKeysTest, MermaidKeySeparatesInputs) {
  const QString code = QStringLiteral("graph TD; A-->B;");
  const QString key = MermaidRenderKey(code, MarkdownTheme::Light);
  EXPECT_NE(key, MermaidRenderKey(code, MarkdownTheme::Dark));
  EXPECT_NE(key, MermaidRenderKey(code, MarkdownTheme::Light,
                                  MarkdownMermaidBackend::kQuickjs));
  EXPECT_NE(key, MermaidRenderKey(QStringLiteral("graph TD; A-->C;"),
                                  MarkdownTheme::Light));
}

}  // namespace
