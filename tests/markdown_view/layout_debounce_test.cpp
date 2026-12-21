#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QStandardPaths>
#include <QWidget>

#include <gtest/gtest.h>

#include "markdown_test_wait.h"
#include "markdown_view.h"

// Layout debouncing is judged by the number of full litehtml layouts.
// documentHeight would give false positives, since it does not change when only
// the height does. layoutCount and documentHeight of qlitehtml are Q_INVOKABLE
// and are called on the markdownHtml widget by name.
int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QStandardPaths::setTestModeEnabled(true);
  QCoreApplication::setOrganizationName(QStringLiteral("md-tests"));
  QCoreApplication::setApplicationName(
      QStringLiteral("layout-debounce-%1")
          .arg(QDateTime::currentMSecsSinceEpoch()));
  QApplication app(argc, argv);
  ::testing::InitGoogleTest(&argc, argv);
  const int result = RUN_ALL_TESTS();
  QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
       QStringLiteral("/markdown-render"))
      .removeRecursively();
  return result;
}

namespace {

// Each paragraph is long enough to wrap at both 400px and 800px whatever the
// glyph widths: a runner whose fonts lack CJK draws it narrow, and a short
// paragraph then fits one line at either width.
QString LongDoc() {
  QString text = QStringLiteral("# Title\n\n");
  for (int i = 0; i < 40; ++i) {
    text += QStringLiteral(
                "Paragraph %1: this text makes the document long enough "
                "to always show the vertical scroll bar, so that its range "
                "changes do not disturb the count. "
                "The quick brown fox jumps over the lazy dog, then keeps "
                "running across the page so this line has to wrap. "
                "The quick brown fox jumps over the lazy dog once more.\n\n")
                .arg(i);
  }
  return text;
}

QWidget* HtmlWidget(MarkdownView& view) {
  return view.findChild<QWidget*>(QStringLiteral("markdownHtml"));
}

int InvokeInt(QWidget* widget, const char* method) {
  int value = -1;
  QMetaObject::invokeMethod(widget, method, Q_RETURN_ARG(int, value));
  return value;
}

int LayoutCount(MarkdownView& view) {
  QWidget* html = HtmlWidget(view);
  return html == nullptr ? -1 : InvokeInt(html, "layoutCount");
}

int DocumentHeight(MarkdownView& view) {
  QWidget* html = HtmlWidget(view);
  return html == nullptr ? -1 : InvokeInt(html, "documentHeight");
}

void PumpMs(int ms) {
  QElapsedTimer clock;
  clock.start();
  while (clock.elapsed() < ms) {
    QApplication::processEvents(QEventLoop::AllEvents, 5);
  }
}

// Rebuilds the layout with a new document and returns the new count.
int SetDocument(MarkdownView& view, const QString& markdown) {
  RenderWaiter waiter(&view);
  view.SetContent(markdown, QString());
  waiter.Wait();
  PumpMs(20);
  return LayoutCount(view);
}

}  // namespace

TEST(LayoutDebounceTest, HeightOnlyResizeKeepsLayout) {
  MarkdownView view;
  view.resize(400, 600);
  view.show();
  view.SetPersistentRenderCacheEnabled(false);
  const int base = SetDocument(view, LongDoc());
  const int height = DocumentHeight(view);
  ASSERT_GT(base, 0);

  view.resize(400, 700);
  PumpMs(50);

  EXPECT_EQ(LayoutCount(view), base) << "a height-only change needs no layout";
  EXPECT_EQ(DocumentHeight(view), height) << "same layout, same height";
}

TEST(LayoutDebounceTest, WidthResizeRelayouts) {
  MarkdownView view;
  view.resize(400, 600);
  view.show();
  view.SetPersistentRenderCacheEnabled(false);
  const int base = SetDocument(view, LongDoc());
  const int narrow_height = DocumentHeight(view);

  view.resize(800, 600);
  PumpMs(50);

  EXPECT_EQ(LayoutCount(view), base + 1);
  EXPECT_NE(DocumentHeight(view), narrow_height)
      << "wider text wraps differently, so the height changes";
}

TEST(LayoutDebounceTest, ViewportDependentDocumentsAlwaysRelayout) {
  MarkdownView view;
  view.resize(500, 600);
  view.show();
  view.SetPersistentRenderCacheEnabled(false);

  const QStringList guarded = {
      QStringLiteral("<div style=\"height:50%\">x</div>"),
      QStringLiteral("<div style=\"height:var(--h);--h:50%\">x</div>"),
      QStringLiteral("<div style=\"position:relative;top:10%\">x</div>"),
      QStringLiteral("<div style=\"position:fixed;top:0\">x</div>"),
      QStringLiteral("<div style=\"height:/*x*/50%\">x</div>"),
  };
  for (const QString& markdown : guarded) {
    const int base = SetDocument(view, markdown);
    view.resize(500, 650);
    PumpMs(50);
    EXPECT_EQ(LayoutCount(view), base + 1)
        << "guard missed: " << markdown.toStdString();
    view.resize(500, 600);
    PumpMs(50);
  }

  // An ordinary document must reset the guard (setHtml computes it every time).
  const int base = SetDocument(view, LongDoc());
  view.resize(500, 650);
  PumpMs(50);
  EXPECT_EQ(LayoutCount(view), base) << "the guard flag stuck";
}

TEST(LayoutDebounceTest, CodeSamplesDoNotDisableTheFastPath) {
  MarkdownView view;
  view.resize(500, 600);
  view.show();
  view.SetPersistentRenderCacheEnabled(false);

  const QString fenced = QStringLiteral(
      "About CSS:\n\n```css\ndiv { height: 100%; position: fixed; }\n```\n");
  const int fenced_base = SetDocument(view, fenced);
  view.resize(500, 650);
  PumpMs(50);
  EXPECT_EQ(LayoutCount(view), fenced_base) << "fenced code taken for real CSS";

  const QString inline_code =
      QStringLiteral("Inline code `height:100%` and `position:fixed`.");
  const int inline_base = SetDocument(view, inline_code);
  view.resize(500, 600);
  PumpMs(50);
  EXPECT_EQ(LayoutCount(view), inline_base) << "inline code taken for real CSS";

  // Line numbers use <table class="md-code">, which must be stripped too.
  view.SetCodeLineNumbers(true);
  PumpMs(50);
  const int numbered_base = SetDocument(view, fenced);
  view.resize(500, 650);
  PumpMs(50);
  EXPECT_EQ(LayoutCount(view), numbered_base) << "numbered code taken for CSS";
}

TEST(LayoutDebounceTest, ConsecutiveZoomIsMerged) {
  MarkdownView view;
  view.resize(500, 600);
  view.show();
  view.SetPersistentRenderCacheEnabled(false);
  const int base = SetDocument(view, LongDoc());

  view.SetZoomFactor(1.1);
  view.SetZoomFactor(1.2);
  view.SetZoomFactor(1.3);
  PumpMs(400);

  EXPECT_EQ(LayoutCount(view), base + 1) << "only the last zoom step counts";
  EXPECT_DOUBLE_EQ(view.zoom(), 1.3);
}

TEST(LayoutDebounceTest, SpacedZoomAppliesEachStep) {
  MarkdownView view;
  view.resize(500, 600);
  view.show();
  view.SetPersistentRenderCacheEnabled(false);
  int count = SetDocument(view, LongDoc());

  view.SetZoomFactor(1.1);
  PumpMs(300);
  EXPECT_EQ(LayoutCount(view), count + 1);

  view.SetZoomFactor(1.2);
  PumpMs(300);
  EXPECT_EQ(LayoutCount(view), count + 2) << "spaced calls lay out once each";
}

TEST(LayoutDebounceTest, PendingZoomCostsNoExtraLayoutOnDocumentSwap) {
  MarkdownView view;
  view.resize(500, 600);
  view.show();
  view.SetPersistentRenderCacheEnabled(false);
  const int base = SetDocument(view, LongDoc());

  view.SetZoomFactor(1.4);
  RenderWaiter waiter(&view);
  view.SetContent(LongDoc() + QStringLiteral("\n\nOne more.\n"), QString());
  waiter.Wait();
  PumpMs(400);

  EXPECT_EQ(LayoutCount(view), base + 1) << "only setHtml may lay out the page";
  EXPECT_DOUBLE_EQ(view.zoom(), 1.4);
}
