#include <QApplication>
#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QImage>
#include <QMetaObject>
#include <QPixmap>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QWidget>

#include <gtest/gtest.h>

#include "markdown_render_context.h"
#include "markdown_test_wait.h"
#include "markdown_view.h"
#include "render_keys.h"

// Behavior of the switches, tested with a real MarkdownView and QLiteHtmlWidget
// (offscreen). The rendered HTML is read through the Q_INVOKABLE html(),
// without using the widget's internal types.
//
// Order matters: gtest runs tests as they are defined, and the "off loads no
// engine" tests must come before any test that renders a formula or diagram,
// because the process shares its engines.
int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  // LoadDefaultCss reads this variable only in the first ApplyDocument; a
  // leftover value would make the theme tests check the wrong CSS.
  qunsetenv("MD_MARKDOWN_CSS");
  // The persistent cache is on by default. Test mode and an application name
  // unique to the run avoid old entries, which would make the render count 0.
  QStandardPaths::setTestModeEnabled(true);
  QCoreApplication::setOrganizationName(QStringLiteral("md-tests"));
  QCoreApplication::setApplicationName(
      QStringLiteral("toggle-%1").arg(QDateTime::currentMSecsSinceEpoch()));
  QApplication app(argc, argv);
  ::testing::InitGoogleTest(&argc, argv);
  const int result = RUN_ALL_TESTS();
  QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
       QStringLiteral("/markdown-render"))
      .removeRecursively();
  return result;
}

namespace {

QString HtmlOf(MarkdownView& view) {
  QWidget* html = view.findChild<QWidget*>(QStringLiteral("markdownHtml"));
  if (html == nullptr) {
    return {};
  }
  QString text;
  QMetaObject::invokeMethod(html, "html", Q_RETURN_ARG(QString, text));
  return text;
}

TEST(RenderTogglesTest, DisabledRenderersDoNotLoadOrRender) {
  MarkdownView view;
  view.SetFormulaRenderingEnabled(false);
  view.SetMermaidRenderingEnabled(false);
  RenderWaiter wait(&view);
  view.SetContent(
      QStringLiteral("Price $x^2$ end\n\n"
                     "```mermaid\nflowchart LR\n    A --> B\n```\n"),
      QString());
  ASSERT_TRUE(wait.Wait());

  const QString html = HtmlOf(view);
  ASSERT_FALSE(html.isEmpty());
  EXPECT_TRUE(html.contains(QStringLiteral("$x^2$"))) << html.toStdString();
  EXPECT_FALSE(html.contains(QStringLiteral("data:image/png;base64")))
      << html.toStdString();
  EXPECT_FALSE(html.contains(QStringLiteral("mj:f/"))) << html.toStdString();
  // The mermaid fence becomes an ordinary code block.
  EXPECT_TRUE(html.contains(QStringLiteral("<pre><code")))
      << html.toStdString();

  const MarkdownRendererStatus status = view.renderer_status();
  EXPECT_FALSE(status.formula.loaded);
  EXPECT_FALSE(status.mermaid.loaded);
}

TEST(RenderTogglesTest, EnablingFormulaRendersOnReapply) {
  MarkdownView view;
  view.SetFormulaRenderingEnabled(false);
  RenderWaiter first(&view);
  view.SetContent(QStringLiteral("$x^2$\n"), QString());
  ASSERT_TRUE(first.Wait());
  EXPECT_FALSE(view.renderer_status().formula.loaded);

  RenderWaiter reapply(&view);
  view.SetFormulaRenderingEnabled(true);
  ASSERT_TRUE(reapply.Wait());
  const QString html = HtmlOf(view);
  EXPECT_TRUE(html.contains(QStringLiteral("mj:f/"))) << html.toStdString();
  EXPECT_FALSE(html.contains(QStringLiteral("data:image/png;base64")))
      << html.toStdString();
  ASSERT_TRUE(view.renderer_status().formula.loaded);

  // Apply again: the formula comes from the content cache and the image from
  // the token cache. Nothing is rendered again and no token is left dangling.
  const MarkdownRendererStatus before = view.renderer_status();
  RenderWaiter line_numbers(&view);
  view.SetCodeLineNumbers(true);
  ASSERT_TRUE(line_numbers.Wait());
  const QString reapply_html = HtmlOf(view);
  EXPECT_TRUE(reapply_html.contains(QStringLiteral("mj:f/")))
      << reapply_html.toStdString();
  const MarkdownRendererStatus after = view.renderer_status();
  EXPECT_EQ(after.formula_context.renders, before.formula_context.renders);
  EXPECT_GT(after.image_context.image_cache_hits,
            before.image_context.image_cache_hits);
}

TEST(ImageTokenTest, TokenIsStableAndUrlSafe) {
  const QString token =
      MakeImageToken(QStringLiteral("f/"), QStringLiteral("D#ff0000|x^2"));
  EXPECT_TRUE(token.startsWith(QStringLiteral("mj:f/")));
  EXPECT_EQ(token.size(), QStringLiteral("mj:f/").size() + 64);
  const QUrl url(token);
  EXPECT_EQ(url.scheme(), QStringLiteral("mj"));
  EXPECT_TRUE(url.host().isEmpty());
  EXPECT_EQ(QString::fromLatin1(url.toEncoded()), token);
  EXPECT_EQ(QUrl::fromEncoded(token.toUtf8()), url);
  EXPECT_EQ(token, MakeImageToken(QStringLiteral("f/"),
                                  QStringLiteral("D#ff0000|x^2")));
  EXPECT_NE(token,
            MakeImageToken(QStringLiteral("f/"), QStringLiteral("D#ff0000|y")));
}

TEST(RenderKeyTest, BackendModeChangesCacheKey) {
  const QColor color(0xff, 0x00, 0x00);
  EXPECT_NE(FormulaRenderKey(QStringLiteral("x^2"), false, color,
                             MarkdownFormulaBackend::kAuto),
            FormulaRenderKey(QStringLiteral("x^2"), false, color,
                             MarkdownFormulaBackend::kNative));
  EXPECT_NE(FormulaRenderKey(QStringLiteral("x^2"), false, color,
                             MarkdownFormulaBackend::kNative),
            FormulaRenderKey(QStringLiteral("x^2"), false, color,
                             MarkdownFormulaBackend::kQuickjs));
  EXPECT_NE(
      MermaidRenderKey(QStringLiteral("graph TD; A-->B;"), MarkdownTheme::Light,
                       MarkdownMermaidBackend::kAuto),
      MermaidRenderKey(QStringLiteral("graph TD; A-->B;"), MarkdownTheme::Light,
                       MarkdownMermaidBackend::kNative));
}

TEST(RenderTogglesTest, LineNumbersToggleChangesStructure) {
  MarkdownView view;
  RenderWaiter first(&view);
  view.SetContent(QStringLiteral("```cpp\nint a;\n```\n"), QString());
  ASSERT_TRUE(first.Wait());
  ASSERT_TRUE(HtmlOf(view).contains(QStringLiteral("<pre><code")));

  RenderWaiter line_numbers_on(&view);
  view.SetCodeLineNumbers(true);
  ASSERT_TRUE(line_numbers_on.Wait());
  QString html = HtmlOf(view);
  EXPECT_TRUE(html.contains(QStringLiteral("<table class=\"md-code\">")))
      << html.toStdString();
  EXPECT_TRUE(html.contains(QStringLiteral("md-code-ln")))
      << html.toStdString();

  RenderWaiter line_numbers_off(&view);
  view.SetCodeLineNumbers(false);
  ASSERT_TRUE(line_numbers_off.Wait());
  html = HtmlOf(view);
  EXPECT_TRUE(html.contains(QStringLiteral("<pre><code")))
      << html.toStdString();
  // Do not assert that "md-code" is missing: the document contains the CSS
  // rules.
  EXPECT_FALSE(html.contains(QStringLiteral("<table class=\"md-code\">")))
      << html.toStdString();
}

TEST(RenderTogglesTest, StatusCountsRenders) {
  MarkdownView view;
  view.ResetRendererStats();
  RenderWaiter wait(&view);
  view.SetContent(QStringLiteral("```cpp\nint a;\n```\n"), QString());
  ASSERT_TRUE(wait.Wait());
  const MarkdownRendererStatus status = view.renderer_status();
  EXPECT_EQ(status.highlight_context.renders, 1U);
}

// A theme change replaces the stylesheet and renders again: the formula colour
// changes, and with it the cache key.
TEST(RenderTogglesTest, ThemeSwitchUpdatesCssAndRerenders) {
  MarkdownView view;
  RenderWaiter first(&view);
  view.SetContent(QStringLiteral("$x$\n"), QString());
  ASSERT_TRUE(first.Wait());
  EXPECT_EQ(view.theme(), MarkdownTheme::Light);
  const QString light_html = HtmlOf(view);
  ASSERT_FALSE(light_html.isEmpty());
  const quint64 renders = view.renderer_status().formula_context.renders;
  ASSERT_GE(renders, 1U);

  RenderWaiter theme_wait(&view);
  view.SetTheme(MarkdownTheme::Dark);
  ASSERT_TRUE(theme_wait.Wait());
  EXPECT_EQ(view.theme(), MarkdownTheme::Dark);
  const QString dark_html = HtmlOf(view);
  EXPECT_NE(light_html, dark_html);
  EXPECT_TRUE(dark_html.contains(QStringLiteral("#0d1117")))
      << dark_html.toStdString();
  // A new colour is a new cache key, so this has to render.
  EXPECT_EQ(view.renderer_status().formula_context.renders, renders + 1);
}

// Outline and document coordinates: outline keeps order and level, AnchorY maps
// a slug to y, and an unknown one gives nullopt instead of passing for "at the
// top".
TEST(RenderTogglesTest, OutlineAndAnchorYFollowDocument) {
  MarkdownView view;
  view.resize(800, 600);
  view.show();
  QApplication::processEvents();

  int changed = 0;
  QObject::connect(&view, &MarkdownView::outlineChanged,
                   [&changed] { ++changed; });
  RenderWaiter wait(&view);
  view.SetContent(QStringLiteral("# A\n\nFirst part\n\n## B\n\nSecond part\n"),
                  QString());
  ASSERT_TRUE(wait.Wait());

  EXPECT_EQ(changed, 1);
  ASSERT_EQ(view.outline().size(), 2);
  EXPECT_EQ(view.outline().at(0).level, 1);
  EXPECT_EQ(view.outline().at(0).text, QStringLiteral("A"));
  EXPECT_EQ(view.outline().at(0).anchor, QStringLiteral("a"));
  EXPECT_EQ(view.outline().at(1).anchor, QStringLiteral("b"));

  const std::optional<int> a = view.AnchorY(QStringLiteral("a"));
  const std::optional<int> b = view.AnchorY(QStringLiteral("b"));
  ASSERT_TRUE(a.has_value()) << "a heading at the top has a coordinate too";
  ASSERT_TRUE(b.has_value());
  EXPECT_GE(*a, 0);
  EXPECT_GT(*b, *a);
  EXPECT_FALSE(view.AnchorY(QStringLiteral("missing")).has_value());
}

// After a re-render the host rebuilds the outline and loses its selection.
// valueChanged is not emitted when the scroll position stays the same, so the
// view must report it once more for the host to restore the section.
TEST(RenderTogglesTest, ReapplyReportsScrollPosition) {
  MarkdownView view;
  view.resize(800, 600);
  view.show();
  RenderWaiter first(&view);
  view.SetContent(QStringLiteral("# A\n\nBody\n"), QString());
  ASSERT_TRUE(first.Wait());

  int reports = 0;
  int last_y = -1;
  QObject::connect(&view, &MarkdownView::viewportScrolled,
                   [&reports, &last_y](int y) {
                     ++reports;
                     last_y = y;
                   });
  RenderWaiter theme_wait(&view);
  view.SetTheme(MarkdownTheme::Dark);
  ASSERT_TRUE(theme_wait.Wait());

  EXPECT_GE(reports, 1) << "a re-render must report the scroll position again";
  EXPECT_EQ(last_y, 0) << "at the top, so the position is 0";
}

// The counters must cover Mermaid, not only highlighting and formulas.
TEST(RenderTogglesTest, StatusCountsMermaidRenders) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  MarkdownView view;
  view.SetRenderCacheDirectory(dir.path());
  RenderWaiter wait(&view);
  view.SetContent(
      QStringLiteral("```mermaid\nflowchart LR\n    A --> B\n```\n"),
      QString());
  ASSERT_TRUE(wait.Wait());
  const MarkdownRendererStatus status = view.renderer_status();
  EXPECT_TRUE(status.mermaid.loaded);
  EXPECT_EQ(status.mermaid_context.renders, 1U);
  EXPECT_EQ(status.mermaid_context.failures, 0U);
}

// Persistent cache switch and directory: on by default; renders are written to
// the temporary directory; clearing removes only this module's subdirectories;
// nothing is written once it is off.
TEST(RenderTogglesTest, PersistentCacheCanBeConfiguredAndCleared) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  MarkdownView view;
  EXPECT_TRUE(view.persistent_render_cache_enabled());

  view.SetRenderCacheDirectory(dir.path());
  EXPECT_EQ(view.render_context().options().cache_directory, dir.path());
  RenderWaiter first(&view);
  view.SetContent(QStringLiteral("$x$\n"), QString());
  ASSERT_TRUE(first.Wait());
  const QString formula_dir =
      QDir(dir.path()).filePath(QStringLiteral("formula"));
  EXPECT_FALSE(QDir(formula_dir).entryList(QDir::Files).isEmpty())
      << "renders must be stored while the cache is on";

  view.ClearPersistentRenderCache();
  EXPECT_TRUE(QDir(formula_dir).entryList(QDir::Files).isEmpty());

  view.SetPersistentRenderCacheEnabled(false);
  EXPECT_FALSE(view.persistent_render_cache_enabled());
  RenderWaiter second(&view);
  view.SetContent(QStringLiteral("$y$\n"), QString());
  ASSERT_TRUE(second.Wait());
  EXPECT_FALSE(QDir(formula_dir).exists()) << "nothing is written when off";
}

// Export writes the worker's PNG unchanged (png_bytes of the pinned image): the
// file starts with the PNG header, and the <img> in the HTML has a relative
// resource path instead of the token and keeps its layout size.
TEST(ExportHtmlTest, WritesOriginalPngBytesAndTagShape) {
  MarkdownView view;
  RenderWaiter wait(&view);
  view.SetContent(QStringLiteral("$$\frac{a}{b}$$\n"), QString());
  ASSERT_TRUE(wait.Wait());
  ASSERT_TRUE(HtmlOf(view).contains(QStringLiteral("mj:f/")));

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString html_path = dir.filePath(QStringLiteral("out.html"));
  ASSERT_TRUE(view.ExportHtml(html_path));

  QDir assets(dir.filePath(QStringLiteral("out_files")));
  const QStringList pngs = assets.entryList(
      QStringList() << QStringLiteral("formula-*.png"), QDir::Files);
  ASSERT_EQ(pngs.size(), 1);
  QFile asset(assets.filePath(pngs.at(0)));
  ASSERT_TRUE(asset.open(QIODevice::ReadOnly));
  EXPECT_TRUE(
      asset.readAll().startsWith(QByteArrayLiteral("\x89PNG\r\n\x1a\n")))
      << "export must write the original PNG bytes, not encode them again";

  QFile html_file(html_path);
  ASSERT_TRUE(html_file.open(QIODevice::ReadOnly | QIODevice::Text));
  const QString html = QString::fromUtf8(html_file.readAll());
  EXPECT_TRUE(html.contains(QStringLiteral("src=\"out_files/formula-")))
      << html.toStdString();
  EXPECT_TRUE(html.contains(QStringLiteral("width=\""))) << html.toStdString();
  EXPECT_TRUE(html.contains(QStringLiteral("height=\""))) << html.toStdString();
}

// The view shows the alt label and reports the URL; the export keeps the
// original remote <img> so a browser can still load it.
TEST(BrokenImageTest, ViewShowsAltLabelExportKeepsRemoteImg) {
  MarkdownView view;
  QSignalSpy failed(&view, &MarkdownView::resourceLoadFailed);
  RenderWaiter wait(&view);
  view.SetContent(QStringLiteral("# T\n\n"
                                 "<img width=\"2172\" height=\"724\" "
                                 "alt=\"banner\" "
                                 "src=\"https://example.com/a.png\" />\n"),
                  QString());
  ASSERT_TRUE(wait.Wait());

  const QString html = HtmlOf(view);
  EXPECT_TRUE(html.contains(
      QStringLiteral("<span class=\"img-missing\">banner</span>")))
      << html.toStdString();
  EXPECT_FALSE(html.contains(QStringLiteral("<img"))) << html.toStdString();
  ASSERT_EQ(failed.size(), 1);
  EXPECT_EQ(failed.at(0).at(0).toUrl(),
            QUrl(QStringLiteral("https://example.com/a.png")));

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString html_path = dir.filePath(QStringLiteral("out.html"));
  ASSERT_TRUE(view.ExportHtml(html_path));
  QFile html_file(html_path);
  ASSERT_TRUE(html_file.open(QIODevice::ReadOnly));
  const QString exported = QString::fromUtf8(html_file.readAll());
  EXPECT_TRUE(
      exported.contains(QStringLiteral("src=\"https://example.com/a.png\"")))
      << exported.toStdString();
  EXPECT_FALSE(exported.contains(QStringLiteral("img-missing\">")))
      << exported.toStdString();
}

}  // namespace
