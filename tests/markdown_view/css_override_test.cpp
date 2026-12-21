#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMetaObject>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>
#include <QWidget>

#include <gtest/gtest.h>

#include "markdown_test_wait.h"
#include "markdown_view.h"

// MD_MARKDOWN_CSS gets its own process, because LoadDefaultCss reads the
// variable only on its first call and setting it later has no effect.
//
// With the override active the CSS stays the override file and a theme only
// changes formulas and Mermaid. Switching to any theme but Light must warn, or
// nothing would explain a light page with dark formulas.
namespace {

QTemporaryDir* g_dir = nullptr;
QStringList g_warnings;

void CaptureWarnings(QtMsgType type, const QMessageLogContext&,
                     const QString& message) {
  if (type == QtWarningMsg) {
    g_warnings << message;
  }
}

QString HtmlOf(MarkdownView& view) {
  QWidget* html = view.findChild<QWidget*>(QStringLiteral("markdownHtml"));
  if (html == nullptr) {
    return {};
  }
  QString text;
  QMetaObject::invokeMethod(html, "html", Q_RETURN_ARG(QString, text));
  return text;
}

}  // namespace

int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  g_dir = new QTemporaryDir();
  const QString css_path = QDir(g_dir->path()).filePath("override.css");
  {
    QFile css(css_path);
    css.open(QIODevice::WriteOnly | QIODevice::Text);
    css.write("body { color: #123456; }\n");
  }
  qputenv("MD_MARKDOWN_CSS", css_path.toUtf8());
  // The persistent cache is on by default; test mode and a unique application
  // name keep the test out of the real cache directory.
  QStandardPaths::setTestModeEnabled(true);
  QCoreApplication::setOrganizationName(QStringLiteral("md-tests"));
  QCoreApplication::setApplicationName(
      QStringLiteral("css-override-%1")
          .arg(QDateTime::currentMSecsSinceEpoch()));

  QApplication app(argc, argv);
  ::testing::InitGoogleTest(&argc, argv);
  const int result = RUN_ALL_TESTS();
  QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
       QStringLiteral("/markdown-render"))
      .removeRecursively();
  delete g_dir;
  return result;
}

namespace {

TEST(CssOverrideTest, ThemeSwitchKeepsOverrideCssAndWarns) {
  MarkdownView view;
  RenderWaiter first(&view);
  view.SetContent(QStringLiteral("$x$\n"), QString());
  ASSERT_TRUE(first.Wait());
  ASSERT_TRUE(HtmlOf(view).contains(QStringLiteral("#123456")));

  const quint64 renders = view.renderer_status().formula_context.renders;
  ASSERT_GE(renders, 1U);

  g_warnings.clear();
  const QtMessageHandler old_handler = qInstallMessageHandler(CaptureWarnings);
  RenderWaiter reapply(&view);
  view.SetTheme(MarkdownTheme::Dark);
  qInstallMessageHandler(old_handler);
  ASSERT_TRUE(reapply.Wait());

  EXPECT_EQ(view.theme(), MarkdownTheme::Dark);
  const QString html = HtmlOf(view);
  EXPECT_TRUE(html.contains(QStringLiteral("#123456")))
      << "the override file is still the only CSS";
  EXPECT_FALSE(html.contains(QStringLiteral("#0d1117")))
      << "the dark theme's CSS must not be mixed in";
  EXPECT_EQ(view.renderer_status().formula_context.renders, renders + 1)
      << "the formula colour follows the theme, so it renders again";

  bool warned = false;
  for (const QString& message : g_warnings) {
    if (message.contains(QStringLiteral("MD_MARKDOWN_CSS"))) {
      warned = true;
    }
  }
  EXPECT_TRUE(warned) << "a theme mixed with override CSS must warn";
}

}  // namespace
