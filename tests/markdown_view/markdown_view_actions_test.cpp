// Two abilities the view passes through: finding and printing. QLiteHtmlWidget
// already provides both; this module only adds guards (empty string, null
// pointer) and conventions, so the tests check the smallest visible behavior: a
// match is found or not, and a PDF really comes out.
//
// Runs headless: the offscreen platform opens no window, and
// QPrinter(PdfFormat) needs no printer and writes to a temporary file. How the
// page looks is not checked here; that needs a real display.
#include <QAbstractScrollArea>
#include <QApplication>
#include <QByteArray>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaObject>
#include <QPalette>
#include <QPrinter>
#include <QScrollBar>
#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>
#include <QTest>
#include <QWidget>

#include <gtest/gtest.h>

#include "markdown_fonts.h"
#include "markdown_test_wait.h"
#include "markdown_theme.h"
#include "markdown_view.h"
#include "md_types.h"
#include "render_keys.h"

int main(int argc, char** argv) {
  // Use offscreen only on Linux without a display. Windows keeps its default
  // platform: the print tests need a print backend, which offscreen lacks (they
  // skip themselves there).
#ifdef Q_OS_LINUX
  if (qEnvironmentVariableIsEmpty("DISPLAY") &&
      qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
  }
#endif
  // The persistent cache is on by default; test mode and a unique application
  // name keep the tests out of the real cache directory.
  QStandardPaths::setTestModeEnabled(true);
  QCoreApplication::setOrganizationName(QStringLiteral("md-tests"));
  QCoreApplication::setApplicationName(
      QStringLiteral("view-actions-%1")
          .arg(QDateTime::currentMSecsSinceEpoch()));
  QApplication app(argc, argv);
  testing::InitGoogleTest(&argc, argv);
  const int result = RUN_ALL_TESTS();
  QDir(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
       QStringLiteral("/markdown-render"))
      .removeRecursively();
  return result;
}

namespace {

// Long enough to paginate for the print tests, with a target for the find
// tests.
QString SampleMarkdown() {
  return QStringLiteral(
      "# Title\n\nThe word needle hides in this text among others.\n\n"
      "## Section two\n\nMore text, so that printing gives at least a page.\n");
}

bool SetContentAndWait(MarkdownView& view, const QString& markdown,
                       const QString& base_dir) {
  RenderWaiter waiter(&view);
  view.SetContent(markdown, base_dir);
  return waiter.Wait();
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

TEST(MarkdownViewStyleTest, ThemeStyleSheetOverridesPerTheme) {
  MarkdownView view;
  view.SetThemeStyleSheet(MarkdownTheme::Light,
                          QStringLiteral("body { color: #010203; }"));
  view.SetThemeStyleSheet(MarkdownTheme::Dark,
                          QStringLiteral("body { color: #040506; }"));
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  EXPECT_TRUE(HtmlOf(view).contains(QStringLiteral("#010203")));

  {
    RenderWaiter waiter(&view);
    view.SetTheme(MarkdownTheme::Dark);
    ASSERT_TRUE(waiter.Wait());
  }
  const QString dark_html = HtmlOf(view);
  EXPECT_TRUE(dark_html.contains(QStringLiteral("#040506")));
  EXPECT_FALSE(dark_html.contains(QStringLiteral("#010203")));

  {
    RenderWaiter waiter(&view);
    view.SetThemeStyleSheet(MarkdownTheme::Dark, QString());
    ASSERT_TRUE(waiter.Wait());
  }
  EXPECT_TRUE(HtmlOf(view).contains(QStringLiteral("#0d1117")));
}

TEST(MarkdownViewStyleTest, AppendThemeStyleSheetKeepsBaseAndClears) {
  MarkdownView view;
  view.SetThemeStyleSheet(MarkdownTheme::Light,
                          QStringLiteral("body { color: #010203; }"));
  view.AppendThemeStyleSheet(MarkdownTheme::Light,
                             QStringLiteral("body { font-size: 17px; }"));
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  QString html = HtmlOf(view);
  EXPECT_TRUE(html.contains(QStringLiteral("#010203")));
  EXPECT_TRUE(html.contains(QStringLiteral("font-size: 17px")));

  {
    RenderWaiter waiter(&view);
    view.AppendThemeStyleSheet(MarkdownTheme::Light, QString());
    ASSERT_TRUE(waiter.Wait());
  }
  html = HtmlOf(view);
  EXPECT_TRUE(html.contains(QStringLiteral("#010203")));
  EXPECT_FALSE(html.contains(QStringLiteral("font-size: 17px")));
}

TEST(MarkdownViewStyleTest, AppendThemeStyleSheetLayersOnDefaultTheme) {
  MarkdownView view;
  view.AppendThemeStyleSheet(MarkdownTheme::Light,
                             QStringLiteral("body { letter-spacing: 1px; }"));
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  const QString html = HtmlOf(view);
  EXPECT_TRUE(html.contains(QStringLiteral("letter-spacing: 1px")));
  // The built-in light.css page background is still there: extra CSS does not
  // replace the whole sheet.
  EXPECT_TRUE(html.contains(QStringLiteral("#ffffff")));
}

TEST(MarkdownFontsCssTest, DefaultsLeaveTheThemeAlone) {
  EXPECT_TRUE(MarkdownFontsCss(MarkdownFonts()).isEmpty());
  const MdBodyFont body = ToMdBodyFont(MarkdownFonts());
  EXPECT_EQ(body.size_px, kMarkdownDefaultTextSizePx);
  EXPECT_EQ(MdBodyFontFamily(body), std::string(kMdDefaultBodyFontFamily));
}

TEST(MarkdownFontsCssTest, ChosenFamiliesGoFirstAndCodeKeepsLineRatio) {
  MarkdownFonts fonts;
  fonts.text_family = QStringLiteral("Inter");
  fonts.text_size_px = 18;
  fonts.code_family = QStringLiteral("JetBrains Mono");
  fonts.code_size_px = 16;
  const QString css = MarkdownFontsCss(fonts);
  EXPECT_TRUE(css.contains(QStringLiteral("font-family: \"Inter\", ")));
  EXPECT_TRUE(css.contains(QStringLiteral("font-size: 18px")));
  EXPECT_TRUE(css.contains(QStringLiteral("\"JetBrains Mono\", ")));
  // 13px code sits on a 20px line in the theme; 16px keeps the ratio.
  EXPECT_TRUE(
      css.contains(QStringLiteral("font-size: 16px; line-height: 25px")));

  const MdBodyFont body = ToMdBodyFont(fonts);
  EXPECT_EQ(body.size_px, 18);
  EXPECT_EQ(body.family.rfind("\"Inter\", ", 0), 0u) << body.family;
}

TEST(MarkdownFontsCssTest, RejectsBadSizesAndCssBreakingNames) {
  MarkdownFonts fonts;
  fonts.text_family = QStringLiteral("Evil\"; } body { color: red");
  fonts.text_size_px = 500;
  fonts.code_size_px = -3;
  const MarkdownFonts normalized = NormalizeMarkdownFonts(fonts);
  EXPECT_EQ(normalized.text_size_px, 0);
  EXPECT_EQ(normalized.code_size_px, 0);
  const QString css = MarkdownFontsCss(fonts);
  EXPECT_EQ(css.count(QLatin1Char('{')), 1) << css.toStdString();
  EXPECT_FALSE(css.contains(QStringLiteral("font-size"))) << css.toStdString();
}

TEST(MarkdownViewStyleTest, DocumentFontsLayerAfterHostStyles) {
  MarkdownView view;
  view.AppendThemeStyleSheet(MarkdownTheme::Light,
                             QStringLiteral("body { font-size: 17px; }"));
  MarkdownFonts fonts;
  fonts.text_family = QStringLiteral("Test Family");
  fonts.text_size_px = 19;
  view.SetDocumentFonts(fonts);
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  QString html = HtmlOf(view);
  const int host = html.indexOf(QStringLiteral("font-size: 17px"));
  const int chosen = html.indexOf(QStringLiteral("font-size: 19px"));
  ASSERT_GE(host, 0);
  ASSERT_GE(chosen, 0);
  EXPECT_GT(chosen, host);
  EXPECT_TRUE(html.contains(QStringLiteral("\"Test Family\"")));

  {
    RenderWaiter waiter(&view);
    view.SetDocumentFonts(MarkdownFonts());
    ASSERT_TRUE(waiter.Wait());
  }
  html = HtmlOf(view);
  EXPECT_FALSE(html.contains(QStringLiteral("Test Family")));
  EXPECT_FALSE(html.contains(QStringLiteral("font-size: 19px")));
}

TEST(MarkdownViewStyleTest, PageBackgroundAppliesToHtmlSurface) {
  MarkdownView view;
  auto* html = view.findChild<QWidget*>(QStringLiteral("markdownHtml"));
  ASSERT_NE(html, nullptr);
  auto* area = qobject_cast<QAbstractScrollArea*>(html);
  ASSERT_NE(area, nullptr);

  view.SetPageBackground(Qt::transparent);
  EXPECT_FALSE(html->autoFillBackground());
  EXPECT_TRUE(html->testAttribute(Qt::WA_TranslucentBackground));
  EXPECT_EQ(html->palette().color(QPalette::Base), QColor(Qt::transparent));
  EXPECT_FALSE(area->viewport()->autoFillBackground());
  EXPECT_TRUE(area->viewport()->testAttribute(Qt::WA_TranslucentBackground));

  view.SetPageBackground(QColor(QStringLiteral("#123456")));
  EXPECT_TRUE(html->autoFillBackground());
  EXPECT_FALSE(html->testAttribute(Qt::WA_TranslucentBackground));
  EXPECT_EQ(html->palette().color(QPalette::Base),
            QColor(QStringLiteral("#123456")));
  EXPECT_TRUE(area->viewport()->autoFillBackground());
}

TEST(MarkdownViewMetricsTest, ViewportHeightMatchesScrollRangeAtAllZooms) {
  QString markdown;
  for (int i = 0; i < 40; ++i) {
    markdown +=
        QStringLiteral(
            "## Section %1\n\nBody text to extend the scroll range.\n\n")
            .arg(i);
  }
  MarkdownView view;
  view.resize(640, 420);
  view.show();
  ASSERT_TRUE(SetContentAndWait(view, markdown, QString()));
  auto* html = view.findChild<QWidget*>(QStringLiteral("markdownHtml"));
  ASSERT_NE(html, nullptr);
  auto* area = qobject_cast<QAbstractScrollArea*>(html);
  ASSERT_NE(area, nullptr);
  auto expect_scroll_range = [&] {
    EXPECT_NEAR(view.DocumentHeight() - view.ViewportHeight(),
                area->verticalScrollBar()->maximum(), 2);
  };

  expect_scroll_range();
  const int viewport_at_100 = view.ViewportHeight();
  view.SetZoomFactor(2.0);
  view.SetScrollPosition(0);  // Applies the pending zoom.
  EXPECT_LT(view.ViewportHeight(), viewport_at_100);
  expect_scroll_range();

  view.SetZoomFactor(0.5);
  view.SetScrollPosition(0);
  EXPECT_GT(view.ViewportHeight(), viewport_at_100);
  expect_scroll_range();
  view.hide();
}

TEST(MarkdownViewActionsTest, FindHits) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  bool wrapped = true;  // Start wrong to see that the call sets it.
  EXPECT_TRUE(view.FindText(QStringLiteral("needle"), MarkdownView::FindFlags(),
                            &wrapped));
  EXPECT_FALSE(wrapped);
}

TEST(MarkdownViewActionsTest, FindMissesWithoutTouchingSelection) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  EXPECT_FALSE(view.FindText(QStringLiteral("no such words"),
                             MarkdownView::FindFlags()));
}

// An empty string is misuse, not "find all": return false without scrolling or
// selecting.
TEST(MarkdownViewActionsTest, EmptyNeedleIsRejected) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  EXPECT_FALSE(view.FindText(QString(), MarkdownView::FindFlags()));
}

TEST(MarkdownViewActionsTest, PrintWritesPdf) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("out.pdf"));

  QPrinter printer(QPrinter::HighResolution);
  printer.setOutputFormat(QPrinter::PdfFormat);
  printer.setOutputFileName(path);
  if (!printer.isValid()) {
    GTEST_SKIP() << "No print backend here (e.g. offscreen), skipping PDF test";
  }
  view.Print(&printer);

  QFile pdf(path);
  ASSERT_TRUE(pdf.open(QIODevice::ReadOnly))
      << "PDF was not written: " << path.toStdString();
  EXPECT_EQ(pdf.read(5), QByteArray("%PDF-"));
  EXPECT_GT(pdf.size(), 1000);  // Smaller means only an empty skeleton.
}

// Printing creates a new DocumentContainer. When only dataCallback was copied
// to it, all token images were blank, so the PDF must contain image objects.
TEST(MarkdownViewActionsTest, PrintIncludesFormulaImage) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, QStringLiteral("$x^2$\n"), QString()));

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("formula.pdf"));

  QPrinter printer(QPrinter::HighResolution);
  printer.setOutputFormat(QPrinter::PdfFormat);
  printer.setOutputFileName(path);
  if (!printer.isValid()) {
    GTEST_SKIP() << "No print backend here (e.g. offscreen), skipping PDF test";
  }
  view.Print(&printer);

  QFile pdf(path);
  ASSERT_TRUE(pdf.open(QIODevice::ReadOnly));
  const QByteArray data = pdf.readAll();
  EXPECT_TRUE(data.contains("/Subtype /Image") ||
              data.contains("/Subtype/Image"))
      << data.left(2000).toStdString();
}

namespace {

int PdfPageCount(const QByteArray& pdf) {
  int count = 0;
  int from = 0;
  while ((from = pdf.indexOf("/Type /Page", from)) >= 0) {
    // Leave out /Type /Pages.
    if (pdf.at(from + 11) != 's') {
      ++count;
    }
    from += 11;
  }
  return count;
}

}  // namespace

// Regression: a HighResolution printer must be laid out in CSS pixels. Device
// pixels (about 9921 wide) were once passed to litehtml as CSS pixels, which
// made the text tiny. The page loop also compared the device page height with
// the logical document height, so there was only ever one page.
TEST(MarkdownViewActionsTest, PrintHighResolutionPaginatesLongDocument) {
  QString markdown;
  for (int i = 0; i < 200; ++i) {
    markdown +=
        QStringLiteral(
            "Paragraph %1: this text is here to fill up printed pages, and "
            "each one is long enough for the document to span several A4 "
            "pages.\n\n")
            .arg(i);
  }
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, markdown, QString()));

  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("long.pdf"));
  QPrinter printer(QPrinter::HighResolution);
  printer.setOutputFormat(QPrinter::PdfFormat);
  printer.setOutputFileName(path);
  if (!printer.isValid()) {
    GTEST_SKIP() << "No print backend here (e.g. offscreen), skipping PDF test";
  }
  view.Print(&printer);

  QFile pdf(path);
  ASSERT_TRUE(pdf.open(QIODevice::ReadOnly));
  const QByteArray bytes = pdf.readAll();
  EXPECT_GE(PdfPageCount(bytes), 2) << "One page for a long document: page and "
                                       "document units may differ again";
}

// A null pointer must not crash when the host forgets to check.
TEST(MarkdownViewActionsTest, PrintNullPrinterIsNoop) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  view.Print(nullptr);
}

TEST(MarkdownViewActionsTest, ClearSelectionClearsFindHighlight) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  ASSERT_TRUE(
      view.FindText(QStringLiteral("needle"), MarkdownView::FindFlags()));
  EXPECT_TRUE(view.has_selection());
  view.ClearSelection();
  EXPECT_FALSE(view.has_selection());
  EXPECT_TRUE(
      view.FindText(QStringLiteral("needle"), MarkdownView::FindFlags()));
}

TEST(MarkdownViewActionsTest, ImageInfoMapsFormulaToken) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, QStringLiteral("$x^2$\n"), QString()));
  const QString key = FormulaRenderKey(QStringLiteral("x^2"), false,
                                       ThemeFormulaColor(view.theme()));
  const QUrl token(MakeImageToken(QStringLiteral("f/"), key));
  const std::optional<MarkdownImageInfo> info = view.ImageInfo(token);
  ASSERT_TRUE(info.has_value());
  EXPECT_EQ(info->kind, MarkdownImageKind::kFormula);
  EXPECT_EQ(info->source, QStringLiteral("x^2"));
  EXPECT_FALSE(info->display);
  EXPECT_FALSE(view.ImagePixmap(token).isNull());
}

TEST(MarkdownViewActionsTest, GeneratedImageUrlsIncludeFormula) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, QStringLiteral("$x^2$\n"), QString()));
  const QVector<QUrl> urls = view.GeneratedImageUrls();
  ASSERT_FALSE(urls.isEmpty());
  EXPECT_TRUE(view.ImageInfo(urls.first()).has_value());
  EXPECT_FALSE(view.ImagePixmap(urls.first()).isNull());
}

TEST(MarkdownViewActionsTest, ExportHtmlCopiesImagesAndRewritesTokens) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString doc_dir = dir.filePath(QStringLiteral("中文 空格&amp"));
  ASSERT_TRUE(QDir().mkpath(doc_dir));
  QImage image(2, 2, QImage::Format_ARGB32);
  image.fill(Qt::red);
  ASSERT_TRUE(image.save(doc_dir + QStringLiteral("/图 1.png")));

  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(
      view, QStringLiteral("$x$\n\n![alt](<图 1.png>)\n"), doc_dir));
  const QString html_path = dir.filePath(QStringLiteral("out & 文件.html"));
  QString error;
  ASSERT_TRUE(view.ExportHtml(html_path, &error)) << error.toStdString();

  QFile html_file(html_path);
  ASSERT_TRUE(html_file.open(QIODevice::ReadOnly));
  const QString html = QString::fromUtf8(html_file.readAll());
  EXPECT_TRUE(
      html.contains(QStringLiteral("out%20%26%20%E6%96%87%E4%BB%B6_files/")));
  EXPECT_FALSE(html.contains(QStringLiteral("mj:")));

  const QDir assets(dir.filePath(QStringLiteral("out & 文件_files")));
  ASSERT_TRUE(assets.exists());
  EXPECT_GE(assets.entryList(QDir::Files).size(), 2);
}

// After cancelling a pending document, a reapply must return to the committed
// one on screen.
TEST(MarkdownViewActionsTest, CancelPendingRenderRollsBackCommittedDoc) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, QStringLiteral("# A\n\nold document\n"),
                                QString()));
  QSignalSpy progress(&view, &MarkdownView::renderProgress);
  view.SetContent(QStringLiteral("$b$\n\n# B\n\nnew document\n"), QString());
  QTRY_VERIFY_WITH_TIMEOUT(progress.count() > 0, 60000);
  view.CancelPendingRender();

  RenderWaiter waiter(&view);
  view.SetTheme(MarkdownTheme::Dark);
  ASSERT_TRUE(waiter.Wait());
  EXPECT_TRUE(
      view.FindText(QStringLiteral("old document"), MarkdownView::FindFlags()));
  EXPECT_FALSE(
      view.FindText(QStringLiteral("new document"), MarkdownView::FindFlags()));
}

// A placeholder is temporary: a commit replaces it, and cancelling goes back to
// the committed document.
TEST(MarkdownViewActionsTest, PlaceholderIsReplacedOrRolledBack) {
  MarkdownView view;
  ASSERT_TRUE(SetContentAndWait(view, QStringLiteral("# A\n\nold document\n"),
                                QString()));
  view.ShowPlaceholder(QStringLiteral("Rendering..."));
  EXPECT_TRUE(
      view.FindText(QStringLiteral("Rendering"), MarkdownView::FindFlags()));

  view.CancelPendingRender();
  EXPECT_TRUE(
      view.FindText(QStringLiteral("old document"), MarkdownView::FindFlags()));
  EXPECT_FALSE(
      view.FindText(QStringLiteral("Rendering"), MarkdownView::FindFlags()));

  view.ShowPlaceholder(QStringLiteral("Rendering..."));
  ASSERT_TRUE(SetContentAndWait(view, QStringLiteral("# B\n\nnew document\n"),
                                QString()));
  EXPECT_TRUE(
      view.FindText(QStringLiteral("new document"), MarkdownView::FindFlags()));
  EXPECT_FALSE(
      view.FindText(QStringLiteral("Rendering"), MarkdownView::FindFlags()));
}

// Changing the document before the last one finished: only the later one may be
// committed.
TEST(MarkdownViewActionsTest, StaleRequestDoesNotCommit) {
  MarkdownView view;
  QSignalSpy progress(&view, &MarkdownView::renderProgress);
  view.SetContent(QStringLiteral("$a+b$\n\n# Old\n"), QString());
  QTRY_VERIFY_WITH_TIMEOUT(progress.count() > 0, 60000);

  QSignalSpy finished(&view, &MarkdownView::renderFinished);
  view.SetContent(QStringLiteral("# New\n\nneedle\n"), QString());
  ASSERT_TRUE(finished.wait(60000));
  EXPECT_TRUE(
      view.FindText(QStringLiteral("needle"), MarkdownView::FindFlags()));
  EXPECT_FALSE(view.FindText(QStringLiteral("Old"), MarkdownView::FindFlags()));
}

// Progress and completion carry the same request_id; one formula makes total 1.
TEST(MarkdownViewActionsTest, EmitsProgressThenFinished) {
  MarkdownView view;
  QSignalSpy finished(&view, &MarkdownView::renderFinished);
  QSignalSpy progress(&view, &MarkdownView::renderProgress);
  view.SetContent(QStringLiteral("$x$\n"), QString());

  ASSERT_TRUE(finished.wait(60000));
  ASSERT_GT(progress.count(), 0);
  EXPECT_EQ(progress.last().at(0).toULongLong(),
            finished.last().at(0).toULongLong());
  EXPECT_GE(progress.last().at(2).toInt(), 1);
}

// Text set directly also counts as a document. SetContent sets markdown_ and
// not current_file_, so checking the file alone would always give false.
TEST(MarkdownViewActionsTest, SetContentMarksDocumentAsPresent) {
  MarkdownView view;
  EXPECT_FALSE(view.has_document());
  ASSERT_TRUE(SetContentAndWait(view, SampleMarkdown(), QString()));
  EXPECT_TRUE(view.has_document());
  EXPECT_TRUE(view.current_file().isEmpty());  // Still no file.
}

}  // namespace

// Hosts focus the view itself; the page inside must end up with the keys.
TEST(MarkdownViewFocusTest, FocusingTheViewFocusesThePage) {
  QWidget window;
  auto* view = new MarkdownView(&window);
  window.show();
  window.activateWindow();
  ASSERT_TRUE(QTest::qWaitForWindowActive(&window));
  view->setFocus(Qt::OtherFocusReason);
  QWidget* focused = QApplication::focusWidget();
  ASSERT_NE(focused, nullptr);
  EXPECT_NE(qobject_cast<QAbstractScrollArea*>(focused), nullptr);
  EXPECT_TRUE(view->isAncestorOf(focused));
  EXPECT_TRUE(view->hasFocus());
}

// Table borders are 1px in the themes. litehtml positions are fractional
// (15px text x 1.7 line height), and rounding a box's position and size
// separately used to leave some collapsed row borders 2px apart; drawing
// on the box edge with a pen also smeared each line over two pixels.
TEST(MarkdownViewBordersTest, TableBordersAreOnePixel) {
  QString markdown = QStringLiteral("| A | B |\n|---|---|\n");
  for (int i = 0; i < 8; ++i) {
    markdown += QStringLiteral("| %1 | x |\n").arg(i);
  }
  MarkdownView view;
  view.resize(640, 600);
  view.show();
  ASSERT_TRUE(SetContentAndWait(view, markdown, QString()));
  const QImage image =
      view.grab().toImage().convertToFormat(QImage::Format_RGB32);
  ASSERT_FALSE(image.isNull());

  auto is_line = [&image](int x, int y) {
    return qGray(image.pixel(x, y)) < 235;
  };
  // The table's left edge: the column with the longest vertical line that
  // is not the scroll area's own full-height frame.
  int border_x = -1;
  int longest = 0;
  for (int x = 4; x < image.width() / 2; ++x) {
    int run = 0;
    int column_longest = 0;
    for (int y = 0; y < image.height(); ++y) {
      run = is_line(x, y) ? run + 1 : 0;
      column_longest = qMax(column_longest, run);
    }
    if (column_longest > longest && column_longest < image.height() - 8) {
      longest = column_longest;
      border_x = x;
    }
  }
  ASSERT_GE(border_x, 0);
  ASSERT_GT(longest, 100);

  // Just inside the left border, in the cell padding: only horizontal
  // borders cross this column. One per row edge (10 rows -> 11 lines).
  const int x = border_x + 3;
  QVector<int> runs;
  int run = 0;
  for (int y = 0; y < image.height(); ++y) {
    if (is_line(x, y)) {
      ++run;
    } else if (run > 0) {
      runs.append(run);
      run = 0;
    }
  }
  ASSERT_EQ(runs.size(), 11);
  for (int length : runs) {
    EXPECT_EQ(length, 1);
  }
}

// litehtml's default stylesheet sets table { font-size: medium }, a browser
// quirks-mode rule, so tables rendered at 16px next to 15px body text. The
// themes make tables inherit; the same word must be as wide in a cell as in
// a paragraph.
TEST(MarkdownViewTableTest, TableTextMatchesBodyTextSize) {
  const QString word = QStringLiteral("MMMMMMMMMMMMMMMMMMMM");
  const QString markdown = word + QStringLiteral("\n\n| . |\n|---|\n| ") +
                           word + QStringLiteral(" |\n");
  MarkdownView view;
  view.resize(640, 400);
  view.show();
  ASSERT_TRUE(SetContentAndWait(view, markdown, QString()));
  const QImage image =
      view.grab().toImage().convertToFormat(QImage::Format_RGB32);
  ASSERT_FALSE(image.isNull());

  // Horizontal extent of dark text in each band of text rows, top to bottom.
  QVector<int> widths;
  int band_left = -1;
  int band_right = -1;
  for (int y = 0; y < image.height(); ++y) {
    int left = -1;
    int right = -1;
    for (int x = 8; x < image.width() - 24; ++x) {
      if (qGray(image.pixel(x, y)) < 110) {
        if (left < 0) {
          left = x;
        }
        right = x;
      }
    }
    if (left >= 0) {
      band_left = band_left < 0 ? left : qMin(band_left, left);
      band_right = qMax(band_right, right);
    } else if (band_left >= 0) {
      widths.append(band_right - band_left + 1);
      band_left = -1;
      band_right = -1;
    }
  }
  // Paragraph, table header ".", table cell.
  ASSERT_GE(widths.size(), 3);
  EXPECT_NEAR(widths.last(), widths.first(), 2)
      << "paragraph " << widths.first() << "px, cell " << widths.last() << "px";
}

namespace {

// Width of the widest band of dark pixels (one text line) in |view|.
int WidestTextLine(MarkdownView& view) {
  const QImage image =
      view.grab().toImage().convertToFormat(QImage::Format_RGB32);
  int widest = 0;
  for (int y = 0; y < image.height(); ++y) {
    int left = -1;
    int right = -1;
    for (int x = 8; x < image.width() - 24; ++x) {
      if (qGray(image.pixel(x, y)) < 110) {
        if (left < 0) {
          left = x;
        }
        right = x;
      }
    }
    if (left >= 0) {
      widest = qMax(widest, right - left + 1);
    }
  }
  return widest;
}

}  // namespace

// Monospace glyphs look larger than body text at the same size, so the
// themes draw inline code at 0.9em; at the body size it would stand out.
// The text size setting reaches the painted page, not just the stylesheet.
TEST(MarkdownViewTableTest, TextSizeSettingScalesBodyText) {
  const QString markdown = QStringLiteral("MMMMMMMMMMMMMMMMMMMM\n");
  MarkdownView normal;
  normal.resize(900, 200);
  normal.show();
  ASSERT_TRUE(SetContentAndWait(normal, markdown, QString()));

  MarkdownView larger;
  larger.resize(900, 200);
  larger.show();
  MarkdownFonts fonts;
  fonts.text_size_px = 24;
  larger.SetDocumentFonts(fonts);
  ASSERT_TRUE(SetContentAndWait(larger, markdown, QString()));

  const int normal_width = WidestTextLine(normal);
  const int larger_width = WidestTextLine(larger);
  ASSERT_GT(normal_width, 0);
  EXPECT_GT(larger_width, normal_width * 1.4)
      << "15px " << normal_width << "px, 24px " << larger_width << "px";
}

TEST(MarkdownViewTableTest, InlineCodeIsSmallerThanBodySize) {
  const QString markdown = QStringLiteral("`MMMMMMMMMMMMMMMMMMMM`\n");
  // At the 15px default, hinting rounds 13.5px and 15px Consolas to the
  // same whole-pixel advance on Windows; a large size keeps the 10% visible.
  MarkdownFonts fonts;
  fonts.text_size_px = 40;
  MarkdownView themed;
  themed.resize(1000, 200);
  themed.show();
  themed.SetDocumentFonts(fonts);
  ASSERT_TRUE(SetContentAndWait(themed, markdown, QString()));

  MarkdownView body_size;
  body_size.resize(1000, 200);
  body_size.show();
  body_size.SetDocumentFonts(fonts);
  body_size.AppendThemeStyleSheet(MarkdownTheme::Light,
                                  QStringLiteral("code { font-size: 1em; }"));
  ASSERT_TRUE(SetContentAndWait(body_size, markdown, QString()));

  const int themed_width = WidestTextLine(themed);
  const int body_width = WidestTextLine(body_size);
  ASSERT_GT(body_width, 0);
  EXPECT_LT(themed_width, body_width * 0.95)
      << "themed " << themed_width << "px, body size " << body_width << "px";
}

namespace {

bool WriteText(const QString& path, const QByteArray& content) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
         file.write(content) == content.size();
}

}  // namespace

// The folder is watched too (Windows in-place saves can slip past the file
// watch), so a change elsewhere in the folder must not reload the document.
TEST(MarkdownViewLiveReloadTest, OtherFilesInTheFolderDoNotReload) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("doc.md"));
  ASSERT_TRUE(WriteText(path, "# Doc\n"));
  MarkdownView view;
  RenderWaiter loaded(&view);
  ASSERT_TRUE(view.LoadFile(path));
  ASSERT_TRUE(loaded.Wait());

  QSignalSpy reloaded(&view, &MarkdownView::documentReloaded);
  QSignalSpy finished(&view, &MarkdownView::renderFinished);
  ASSERT_TRUE(WriteText(dir.filePath(QStringLiteral("other.md")), "x\n"));
  ASSERT_TRUE(QFile::remove(dir.filePath(QStringLiteral("other.md"))));
  // Longer than the 200ms settle delay, so a check would have run.
  QTest::qWait(600);
  EXPECT_EQ(reloaded.count(), 0);
  EXPECT_EQ(finished.count(), 0);
}

// An in-place save reaches both watches; the document renders once.
TEST(MarkdownViewLiveReloadTest, InPlaceSaveReloadsOnce) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("doc.md"));
  ASSERT_TRUE(WriteText(path, "# Before\n"));
  MarkdownView view;
  RenderWaiter loaded(&view);
  ASSERT_TRUE(view.LoadFile(path));
  ASSERT_TRUE(loaded.Wait());

  QSignalSpy reloaded(&view, &MarkdownView::documentReloaded);
  ASSERT_TRUE(WriteText(path, "# After\n"));
  ASSERT_TRUE(reloaded.wait(30000));
  EXPECT_TRUE(HtmlOf(view).contains(QStringLiteral("After")));
  QTest::qWait(600);
  EXPECT_EQ(reloaded.count(), 1);
}

// Agents and many editors save by writing a temporary file and renaming it
// over the document, often several times in a row. That must reload once and
// keep the reader where they were, not reopen the document at the top.
TEST(MarkdownViewLiveReloadTest, ReplacingSaveKeepsScrollAndReloadsOnce) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("doc.md"));
  QByteArray body;
  for (int i = 0; i < 200; ++i) {
    body += "Paragraph " + QByteArray::number(i) + "\n\n";
  }
  ASSERT_TRUE(WriteText(path, "# Before\n\n" + body));
  MarkdownView view;
  view.resize(600, 300);
  view.show();
  RenderWaiter loaded(&view);
  ASSERT_TRUE(view.LoadFile(path));
  ASSERT_TRUE(loaded.Wait());

  auto* area = view.findChild<QAbstractScrollArea*>();
  ASSERT_NE(area, nullptr);
  QScrollBar* bar = area->verticalScrollBar();
  ASSERT_GT(bar->maximum(), 1000);
  bar->setValue(1000);

  QSignalSpy reloaded(&view, &MarkdownView::documentReloaded);
  const QString temp = dir.filePath(QStringLiteral("doc.md.tmp"));
  for (int i = 0; i < 3; ++i) {
    ASSERT_TRUE(WriteText(temp, "# After\n\n" + body));
    QFile::remove(path);
    ASSERT_TRUE(QFile::rename(temp, path));
    QTest::qWait(50);
  }
  ASSERT_TRUE(reloaded.wait(30000));
  EXPECT_TRUE(HtmlOf(view).contains(QStringLiteral("After")));
  EXPECT_EQ(bar->value(), 1000);
  QTest::qWait(800);
  EXPECT_EQ(reloaded.count(), 1);
}
