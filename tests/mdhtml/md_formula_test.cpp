#include "md_formula.h"

#include <string>

#include <gtest/gtest.h>

namespace {

#if defined(QLITEMD_MDHTML_QUICKJS)

TEST(MdFormulaTest, AutoRendersSvgAndReportsBackend) {
  MdFormulaEngine engine;
  MdFormulaBackend used = MdFormulaBackend::kQuickjs;
  const MdFormulaResult result =
      engine.Render("x^2", false, MdColor{0xff, 0x00, 0x00, 0xff},
                    MdFormulaBackend::kAuto, &used);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(result.svg.svg.rfind("<svg", 0), 0u) << result.svg.svg;
  EXPECT_GT(result.svg.width, 0);
  EXPECT_GT(result.svg.height, 0);
  EXPECT_EQ(used, result.backend_used);
#if defined(QLITEMD_MDHTML_FORMULA_RATEX)
  EXPECT_EQ(used, MdFormulaBackend::kNative);
#else
  EXPECT_EQ(used, MdFormulaBackend::kQuickjs);
#endif
}

TEST(MdFormulaTest, DisplayModeChangesMetrics) {
  MdFormulaEngine engine;
  const MdFormulaResult inline_result =
      engine.Render("\\sum_{i=0}^n i", false, MdColor{});
  const MdFormulaResult display_result =
      engine.Render("\\sum_{i=0}^n i", true, MdColor{});
  ASSERT_TRUE(inline_result.ok) << inline_result.error;
  ASSERT_TRUE(display_result.ok) << display_result.error;
  EXPECT_GT(display_result.svg.height, inline_result.svg.height);
}

// The em follows the document's text size: doubling it doubles the box,
// under every compiled backend.
TEST(MdFormulaTest, EmSizeScalesTheFormula) {
  MdFormulaEngine engine;
  for (const MdFormulaBackend mode :
       {MdFormulaBackend::kNative, MdFormulaBackend::kQuickjs}) {
    const MdFormulaResult base =
        engine.Render("a^2 + b^2", false, MdColor{}, mode, nullptr, 16.0);
    const MdFormulaResult doubled =
        engine.Render("a^2 + b^2", false, MdColor{}, mode, nullptr, 32.0);
    ASSERT_TRUE(base.ok) << base.error;
    ASSERT_TRUE(doubled.ok) << doubled.error;
    EXPECT_NEAR(doubled.svg.width, base.svg.width * 2, 2)
        << static_cast<int>(base.backend_used);
    EXPECT_NEAR(doubled.svg.height, base.svg.height * 2, 2)
        << static_cast<int>(base.backend_used);
  }
}

TEST(MdFormulaTest, HandlesStructuredFormulas) {
  MdFormulaEngine engine;
  for (const char* tex :
       {"\\sum_{i=1}^{n} x_i^2",
        "\\int_{-\\infty}^{\\infty} e^{-x^2}\\,dx = \\sqrt{\\pi}",
        "\\nabla \\cdot \\mathbf{E} = \\frac{\\rho}{\\varepsilon_0}"}) {
    for (const MdFormulaBackend mode :
         {MdFormulaBackend::kNative, MdFormulaBackend::kQuickjs}) {
      const MdFormulaResult first = engine.Render(tex, true, MdColor{}, mode);
      ASSERT_TRUE(first.ok) << tex << first.error;
      // Equal input gives equal output, or the caches would be wrong.
      EXPECT_EQ(engine.Render(tex, true, MdColor{}, mode).svg.svg,
                first.svg.svg);
    }
  }
}

// MathJax accepts much broken TeX. These only must not crash or claim success
// without a picture.
TEST(MdFormulaTest, MalformedTexNeverCrashes) {
  MdFormulaEngine engine;
  for (const char* tex : {"\\frac{", "$$$", "\\begin{matrix}", "{}{}{"}) {
    const MdFormulaResult result = engine.Render(tex, false, MdColor{});
    EXPECT_TRUE(!result.ok || result.svg.width > 0) << tex;
  }
}

TEST(MdFormulaTest, EmptyTexFails) {
  MdFormulaEngine engine;
  EXPECT_FALSE(engine.Render("   ", false, MdColor{}).ok);
}

TEST(MdFormulaTest, ExplicitQuickJsRendersAndReportsBackend) {
  MdFormulaEngine engine;
  MdFormulaBackend used = MdFormulaBackend::kAuto;
  const MdFormulaResult result =
      engine.Render("x^2", false, MdColor{0xff, 0x00, 0x00, 0xff},
                    MdFormulaBackend::kQuickjs, &used);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(used, MdFormulaBackend::kQuickjs);
  EXPECT_EQ(result.backend_used, MdFormulaBackend::kQuickjs);
  EXPECT_NE(result.svg.svg.find("#ff0000"), std::string::npos)
      << result.svg.svg;
}

#if defined(QLITEMD_MDHTML_FORMULA_RATEX)

TEST(MdFormulaTest, ExplicitNativeRendersAndReportsBackend) {
  MdFormulaEngine engine;
  MdFormulaBackend used = MdFormulaBackend::kAuto;
  const MdFormulaResult result =
      engine.Render("x^2", false, MdColor{0xff, 0x00, 0x00, 0xff},
                    MdFormulaBackend::kNative, &used);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(used, MdFormulaBackend::kNative);
  EXPECT_EQ(result.backend_used, MdFormulaBackend::kNative);
  EXPECT_NE(result.svg.svg.find("#ff0000"), std::string::npos)
      << result.svg.svg;
}

#endif

#if defined(QLITEMD_MDHTML_FORMULA_RATEX)

// The whole point of auto: a formula RaTeX rejects must still render via
// MathJax, and the explicit-native request for it must fail.
TEST(MdFormulaTest, AutoFallsBackToQuickJsWhenNativeRejectsFormula) {
  MdFormulaEngine engine;
  const char* const tex = "\\bbox[5px,border:1px solid red]{x}";
  EXPECT_FALSE(
      engine.Render(tex, false, MdColor{}, MdFormulaBackend::kNative).ok);

  MdFormulaBackend used = MdFormulaBackend::kNative;
  const MdFormulaResult result =
      engine.Render(tex, false, MdColor{}, MdFormulaBackend::kAuto, &used);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(used, MdFormulaBackend::kQuickjs);
  EXPECT_EQ(result.backend_used, MdFormulaBackend::kQuickjs);
}

#endif

#endif  // QLITEMD_MDHTML_QUICKJS

TEST(MdFormulaTest, RenderKeyNormalizesWhitespaceAndColor) {
  EXPECT_EQ(MdFormulaRenderKey(" x^2 ", false, MdColor{0, 0, 0, 255}),
            MdFormulaRenderKey("x^2", false, MdColor{0, 0, 0, 255}));
  EXPECT_NE(MdFormulaRenderKey("x^2", false, MdColor{0, 0, 0, 255}),
            MdFormulaRenderKey("x^2", true, MdColor{0, 0, 0, 255}));
  EXPECT_NE(MdFormulaRenderKey("x^2", false, MdColor{0, 0, 0, 255}),
            MdFormulaRenderKey("x^2", false, MdColor{255, 255, 255, 255}));
}

TEST(MdFormulaTest, RenderKeySeparatesEmSizes) {
  EXPECT_NE(
      MdFormulaRenderKey("x", false, MdColor{}, MdFormulaBackend::kAuto, 16.0),
      MdFormulaRenderKey("x", false, MdColor{}, MdFormulaBackend::kAuto, 20.0));
  EXPECT_EQ(MdFormulaRenderKey("x", false, MdColor{}),
            MdFormulaRenderKey("x", false, MdColor{}, MdFormulaBackend::kAuto,
                               MdFormulaEmPx(kMdDefaultBodyFontPx)));
}

TEST(MdFormulaTest, RenderKeySeparatesBackendModes) {
  const std::string auto_key =
      MdFormulaRenderKey("x^2", false, MdColor{}, MdFormulaBackend::kAuto);
  const std::string native_key =
      MdFormulaRenderKey("x^2", false, MdColor{}, MdFormulaBackend::kNative);
  const std::string quickjs_key =
      MdFormulaRenderKey("x^2", false, MdColor{}, MdFormulaBackend::kQuickjs);
  EXPECT_NE(auto_key, native_key);
  EXPECT_NE(auto_key, quickjs_key);
  EXPECT_NE(native_key, quickjs_key);
}

}  // namespace
