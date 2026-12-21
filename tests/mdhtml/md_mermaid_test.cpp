#include "md_mermaid.h"

#include <atomic>
#include <chrono>
#include <memory>
#include <string>

#include <gtest/gtest.h>

#include "md_font_metrics.h"

namespace {

class RecordingMetrics : public MdFontMetrics {
 public:
  std::string ResolveFamily(std::string_view css_list) const override {
    (void)css_list;
    return "Test Sans";
  }

  MdTextMetrics Measure(std::string_view text,
                        const MdFontSpec& font) const override {
    ++calls;
    MdTextMetrics metrics;
    metrics.width = static_cast<double>(text.size()) * font.size_px * 0.5;
    metrics.ascent = font.size_px * 0.8;
    metrics.descent = font.size_px * 0.2;
    return metrics;
  }

  std::string Fingerprint() const override { return "recording-v1"; }

  mutable std::atomic<int> calls{0};
};

#if defined(QLITEMD_MDHTML_MERMAID_MERMAN) || defined(QLITEMD_MDHTML_QUICKJS)

// Blanks the root id, which counts up with every render and prefixes the
// ids and CSS selectors inside the SVG.
std::string WithoutId(std::string svg) {
  const std::string marker = "id=\"";
  const std::size_t start = svg.find(marker) + marker.size();
  const std::string id = svg.substr(start, svg.find('"', start) - start);
  for (std::size_t at = svg.find(id); at != std::string::npos;
       at = svg.find(id, at)) {
    svg.erase(at, id.size());
  }
  return svg;
}

TEST(MdMermaidTest, RendersSvgForBothThemes) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  ASSERT_TRUE(engine.EnsureLoaded());

  const MdMermaidResult light =
      engine.Render("graph TD; A[Hello]-->B[World];", MdTheme::Light);
  ASSERT_TRUE(light.ok) << light.error;
  EXPECT_EQ(light.svg.svg.rfind("<svg", 0), 0u) << light.svg.svg;
  EXPECT_GT(light.svg.width, 0);
  EXPECT_GT(light.svg.height, 0);
  EXPECT_GT(metrics->calls.load(), 0);

  const MdMermaidResult dark =
      engine.Render("graph TD; A[Hello]-->B[World];", MdTheme::Dark);
  ASSERT_TRUE(dark.ok) << dark.error;
  EXPECT_GT(dark.svg.width, 0);
  EXPECT_NE(dark.svg.svg, light.svg.svg);
}

// Node labels use the body font, not Mermaid's 16px default, under every
// compiled backend and both themes.
TEST(MdMermaidTest, LabelsUseBodyFont) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  ASSERT_TRUE(engine.EnsureLoaded());
  MdBodyFont custom;
  custom.family = "\"Test Sans\", sans-serif";
  custom.size_px = 21;
  for (const MdBodyFont& font : {MdBodyFont(), custom}) {
    const std::string expected =
        "font-size:" + std::to_string(font.size_px) + "px";
    for (const MdMermaidBackend mode :
         {MdMermaidBackend::kNative, MdMermaidBackend::kQuickjs}) {
      for (const MdTheme theme : {MdTheme::Light, MdTheme::Dark}) {
        const MdMermaidResult result = engine.Render(
            "graph TD; A[Hello]-->B[World];", theme, mode, nullptr, font);
        ASSERT_TRUE(result.ok) << result.error;
        const std::string& svg = result.svg.svg;
        EXPECT_NE(svg.find(expected), std::string::npos)
            << static_cast<int>(result.backend_used) << " " << expected;
        EXPECT_EQ(svg.find("font-size:16px"), std::string::npos)
            << static_cast<int>(result.backend_used);
        EXPECT_NE(svg.find("Test Sans"), std::string::npos)
            << static_cast<int>(result.backend_used);
      }
    }
  }
}

#if defined(QLITEMD_MDHTML_MERMAID_MERMAN)

// merman wraps flowchart labels at a fixed width; a larger label font scales
// that width, so a label that fits on one line at 15px still does at 22px.
// RecordingMetrics makes "Hello  World!!" 105px wide at 15px and 154px at
// 22px, past merman's unscaled 120px.
TEST(MdMermaidTest, LargerLabelsKeepTheirWrapPoints) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  ASSERT_TRUE(engine.EnsureLoaded());
  MdBodyFont large;
  large.size_px = 22;
  const char* code = "graph TD; A[\"Hello  World!!\"];";
  const MdMermaidResult normal = engine.Render(
      code, MdTheme::Light, MdMermaidBackend::kNative, nullptr, MdBodyFont());
  const MdMermaidResult scaled = engine.Render(
      code, MdTheme::Light, MdMermaidBackend::kNative, nullptr, large);
  ASSERT_TRUE(normal.ok) << normal.error;
  ASSERT_TRUE(scaled.ok) << scaled.error;
  // Padding is fixed, so one line grows ~1.15x here; a second line ~1.6x.
  EXPECT_LT(scaled.svg.height, normal.svg.height * 1.4)
      << normal.svg.height << " -> " << scaled.svg.height;
}

#endif

TEST(MdMermaidTest, RendersOtherDiagramKinds) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  const char* const sources[] = {
      "sequenceDiagram\n    Alice->>Bob: hi\n    Bob-->>Alice: ok\n",
      "classDiagram\n  class Base {\n    +Run() void\n  }\n"
      "  Base <|-- Child\n  Base : <<widget>>\n",
      // YAML front matter must stay ahead of the injected theme directive.
      "---\ntitle: demo\n---\nflowchart LR\n    X --> Y\n",
  };
  for (const char* source : sources) {
    for (const MdMermaidBackend mode :
         {MdMermaidBackend::kNative, MdMermaidBackend::kQuickjs}) {
      const MdMermaidResult result =
          engine.Render(source, MdTheme::Light, mode);
      ASSERT_TRUE(result.ok) << source << result.error;
      EXPECT_GT(result.svg.width, 0) << source;
      EXPECT_GT(result.svg.height, 0) << source;
    }
  }
}

// The theme is a per-diagram directive: switching themes on one engine must
// not affect later renders. Equal input also has to give equal output, or
// the caches would be wrong.
TEST(MdMermaidTest, ThemesDoNotLeakAcrossRenders) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  const char* const source = "flowchart LR\n    X --> Y\n";
  for (const MdMermaidBackend mode :
       {MdMermaidBackend::kNative, MdMermaidBackend::kQuickjs}) {
    const MdMermaidResult light = engine.Render(source, MdTheme::Light, mode);
    const MdMermaidResult dark = engine.Render(source, MdTheme::Dark, mode);
    ASSERT_TRUE(light.ok) << light.error;
    ASSERT_TRUE(dark.ok) << dark.error;
    EXPECT_NE(WithoutId(light.svg.svg), WithoutId(dark.svg.svg));
    EXPECT_EQ(WithoutId(engine.Render(source, MdTheme::Light, mode).svg.svg),
              WithoutId(light.svg.svg));
    EXPECT_EQ(WithoutId(engine.Render(source, MdTheme::Dark, mode).svg.svg),
              WithoutId(dark.svg.svg));
  }
}

// A rejected diagram must settle right away. When mermaid.js's error path did
// not, one bad diagram ran the job loop for up to 30 seconds.
TEST(MdMermaidTest, RenderErrorSettlesPromptly) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  const auto start = std::chrono::steady_clock::now();
  EXPECT_FALSE(engine
                   .Render("notadiagram\n    A --> B\n", MdTheme::Light,
                           MdMermaidBackend::kQuickjs)
                   .ok);
  EXPECT_LT(std::chrono::steady_clock::now() - start, std::chrono::seconds(5));
}

// Mermaid may accept or reject these; they only must not crash or claim
// success without a picture.
TEST(MdMermaidTest, MalformedCodeNeverCrashes) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  for (const char* source :
       {"flowchart TD\n    A[\n", "sequenceDiagram\n    ???\n", ""}) {
    const MdMermaidResult result = engine.Render(source, MdTheme::Light);
    EXPECT_TRUE(!result.ok || result.svg.width > 0) << source;
  }
}

TEST(MdMermaidTest, InvalidSourceFails) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  ASSERT_TRUE(engine.EnsureLoaded());
  EXPECT_FALSE(engine.Render("this is not mermaid", MdTheme::Light).ok);
}

#else

TEST(MdMermaidTest, MissingBackendFailsGracefully) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  EXPECT_FALSE(engine.EnsureLoaded());
  EXPECT_FALSE(engine.Render("graph TD; A-->B;", MdTheme::Light).ok);
}

#endif

TEST(MdMermaidTest, RenderKeyIncludesThemeAndFingerprint) {
  RecordingMetrics metrics;
  const std::string light =
      MdMermaidRenderKey("graph TD; A-->B;", MdTheme::Light, metrics);
  const std::string dark =
      MdMermaidRenderKey("graph TD; A-->B;", MdTheme::Dark, metrics);
  EXPECT_NE(light, dark);
  EXPECT_NE(light.find("recording-v1"), std::string::npos) << light;
  EXPECT_NE(light.find("graph TD; A-->B;"), std::string::npos) << light;
}

TEST(MdMermaidTest, RenderKeySeparatesBackendModes) {
  RecordingMetrics metrics;
  const std::string auto_key = MdMermaidRenderKey(
      "graph TD; A-->B;", MdTheme::Light, metrics, MdMermaidBackend::kAuto);
  const std::string native_key = MdMermaidRenderKey(
      "graph TD; A-->B;", MdTheme::Light, metrics, MdMermaidBackend::kNative);
  const std::string quickjs_key = MdMermaidRenderKey(
      "graph TD; A-->B;", MdTheme::Light, metrics, MdMermaidBackend::kQuickjs);
  EXPECT_NE(auto_key, native_key);
  EXPECT_NE(auto_key, quickjs_key);
  EXPECT_NE(native_key, quickjs_key);
}

#if defined(QLITEMD_MDHTML_QUICKJS)

// A quickjs-explicit request must render through mermaid.js regardless of
// whether merman is compiled in, and must report the backend it used.
TEST(MdMermaidTest, ExplicitQuickJsRendersAndReportsBackend) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  ASSERT_TRUE(engine.EnsureLoaded());

  MdMermaidBackend used = MdMermaidBackend::kAuto;
  const MdMermaidResult result =
      engine.Render("graph TD; A[Hello]-->B[World];", MdTheme::Light,
                    MdMermaidBackend::kQuickjs, &used);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(used, MdMermaidBackend::kQuickjs);
  EXPECT_EQ(result.backend_used, MdMermaidBackend::kQuickjs);
}

#endif

#if defined(QLITEMD_MDHTML_MERMAID_MERMAN)

// In a build with merman, auto resolves to the native backend for a
// supported diagram; an invalid diagram fails under every mode.
TEST(MdMermaidTest, AutoPrefersNativeAndReportsIt) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  ASSERT_TRUE(engine.EnsureLoaded());

  MdMermaidBackend used = MdMermaidBackend::kQuickjs;
  const MdMermaidResult result =
      engine.Render("graph TD; A[Hello]-->B[World];", MdTheme::Light,
                    MdMermaidBackend::kAuto, &used);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(used, MdMermaidBackend::kNative);
  EXPECT_EQ(result.backend_used, MdMermaidBackend::kNative);
}

TEST(MdMermaidTest, ExplicitNativeRendersAndReportsBackend) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  ASSERT_TRUE(engine.EnsureLoaded());

  MdMermaidBackend used = MdMermaidBackend::kAuto;
  const MdMermaidResult result =
      engine.Render("graph TD; A[Hello]-->B[World];", MdTheme::Light,
                    MdMermaidBackend::kNative, &used);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(used, MdMermaidBackend::kNative);
}

TEST(MdMermaidTest, InvalidSourceFailsUnderEveryMode) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  ASSERT_TRUE(engine.EnsureLoaded());
  for (const MdMermaidBackend mode :
       {MdMermaidBackend::kAuto, MdMermaidBackend::kNative,
        MdMermaidBackend::kQuickjs}) {
    const MdMermaidResult result =
        engine.Render("this is not mermaid", MdTheme::Light, mode);
    EXPECT_FALSE(result.ok) << static_cast<int>(mode);
  }
}

#endif

#if defined(QLITEMD_MDHTML_MERMAID_MERMAN) && defined(QLITEMD_MDHTML_QUICKJS)

// The whole point of auto: a diagram merman rejects must still render via
// mermaid.js, and the explicit-native request for it must fail.
TEST(MdMermaidTest, AutoFallsBackToQuickJsWhenNativeRejectsDiagram) {
  auto metrics = std::make_shared<RecordingMetrics>();
  MdMermaidEngine engine(metrics);
  ASSERT_TRUE(engine.EnsureLoaded());

  // sankey-beta is not in this merman build's feature set (VERSION.md).
  const char* const code = "sankey-beta\n\nA,B,10\n";
  EXPECT_FALSE(
      engine.Render(code, MdTheme::Light, MdMermaidBackend::kNative).ok);

  MdMermaidBackend used = MdMermaidBackend::kNative;
  const MdMermaidResult result =
      engine.Render(code, MdTheme::Light, MdMermaidBackend::kAuto, &used);
  ASSERT_TRUE(result.ok) << result.error;
  EXPECT_EQ(used, MdMermaidBackend::kQuickjs);
  EXPECT_EQ(result.backend_used, MdMermaidBackend::kQuickjs);
}

#endif

}  // namespace
