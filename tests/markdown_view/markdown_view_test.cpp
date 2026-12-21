#include "markdown_view.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImage>
#include <QString>
#include <QTemporaryDir>
#include <QUrl>
#include <QVector>

#include <gtest/gtest.h>

// This module's part of the "Copy" button: from a copy: link to the source to
// copy.
//
// Only this part, because qlitehtml paints code blocks itself and synthetic
// mouse events never hit the link. The step from click to linkClicked is
// qlitehtml's own and already used by links within the page; catching the
// signal and looking up the source is ours. The wiring in the widget
// (connecting the callback, rebuilding the table per document) is checked by
// hand.
namespace {

const QHash<QString, QString> kBlocks = {
    {QStringLiteral("0"), QStringLiteral("int a = 1;\n")},
    {QStringLiteral("1"), QStringLiteral("print(2)\n")},
};

TEST(MarkdownViewCopyTest, ResolvesRegisteredIdToRawSource) {
  EXPECT_EQ(CopyTextForLink(QUrl(QStringLiteral("copy:0")), kBlocks),
            QStringLiteral("int a = 1;\n"));
  EXPECT_EQ(CopyTextForLink(QUrl(QStringLiteral("copy:1")), kBlocks),
            QStringLiteral("print(2)\n"));
}

// An unknown id (a link from an old document, edited HTML) gives an empty
// string, and the caller leaves the clipboard alone instead of clearing it.
TEST(MarkdownViewCopyTest, UnknownIdYieldsEmpty) {
  EXPECT_TRUE(
      CopyTextForLink(QUrl(QStringLiteral("copy:99")), kBlocks).isEmpty());
}

// Other links are not copy buttons: always empty, and the caller forwards them
// to the host.
TEST(MarkdownViewCopyTest, OtherSchemesYieldEmpty) {
  EXPECT_TRUE(
      CopyTextForLink(QUrl(QStringLiteral("https://example.com/")), kBlocks)
          .isEmpty());
  EXPECT_TRUE(CopyTextForLink(QUrl(QStringLiteral("file:///tmp/a.md")), kBlocks)
                  .isEmpty());
}

// ---------- The two guards of ReadResourceForUrl ----------

// Normal case: an image inside the document's directory is read.
TEST(MarkdownViewResourceTest, ReadsFileInsideBaseDir) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString image = dir.filePath(QStringLiteral("pic.png"));
  {
    QFile file(image);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("PNG");
  }
  const QByteArray data =
      ReadResourceForUrl(QUrl::fromLocalFile(image), dir.path());
  EXPECT_EQ(data, QByteArray("PNG"));
}

// Files outside the document's directory are refused: <img src="/etc/passwd">
// or file:///.../.ssh/id_rsa must not end up in the document.
TEST(MarkdownViewResourceTest, RejectsFileOutsideBaseDir) {
  QTemporaryDir base;
  QTemporaryDir other;
  ASSERT_TRUE(base.isValid() && other.isValid());
  const QString secret = other.filePath(QStringLiteral("id_rsa"));
  {
    QFile file(secret);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("secret");
  }
  EXPECT_TRUE(
      ReadResourceForUrl(QUrl::fromLocalFile(secret), base.path()).isEmpty());
  // A shared prefix that is not a parent (/a/b and /a/bc) is refused too.
  const QString trick = base.path() + QStringLiteral("x/evil.png");
  QDir().mkpath(QFileInfo(trick).absolutePath());
  {
    QFile file(trick);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("x");
  }
  EXPECT_TRUE(
      ReadResourceForUrl(QUrl::fromLocalFile(trick), base.path()).isEmpty());
}

// Without a base directory every local file is refused (only data: URIs work).
TEST(MarkdownViewResourceTest, RejectsLocalFileWithoutBaseDir) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString image = dir.filePath(QStringLiteral("pic.png"));
  {
    QFile file(image);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("PNG");
  }
  EXPECT_TRUE(
      ReadResourceForUrl(QUrl::fromLocalFile(image), QString()).isEmpty());
}

// A data: URI of up to 16 MB is decoded.
TEST(MarkdownViewResourceTest, DecodesSmallDataUri) {
  const QByteArray png("PNGDATA");
  const QUrl url(QStringLiteral("data:image/png;base64,") +
                 QString::fromLatin1(png.toBase64()));
  EXPECT_EQ(ReadResourceForUrl(url, QString()), png);
}

// A huge data: URI is not decoded: gigabytes of base64 in a malicious document
// would fill the memory.
TEST(MarkdownViewResourceTest, RejectsOversizedDataUri) {
  // Over 23 MB encoded, above the limit of (16MB/3+1)*4.
  QString big = QStringLiteral("data:image/png;base64,");
  big += QString(23 * 1024 * 1024, QLatin1Char('A'));
  EXPECT_TRUE(ReadResourceForUrl(QUrl(big), QString()).isEmpty());
}

// ---------- Unloadable images become alt-text labels ----------

// A remote banner must not leave a 2172x724 blank box: it turns into its
// alt text, and the URL is reported.
TEST(MarkdownViewBrokenImageTest, RemoteImageBecomesAltLabel) {
  const QString html = QStringLiteral(
      "<p><img width=\"2172\" height=\"724\" alt=\"banner\" "
      "src=\"https://example.com/a.png\" /></p>");
  QVector<QUrl> failed;
  const QString out = ReplaceUnloadableImages(html, QString(), &failed);
  EXPECT_EQ(out,
            QStringLiteral("<p><span class=\"img-missing\">banner</span></p>"));
  ASSERT_EQ(failed.size(), 1);
  EXPECT_EQ(failed.at(0), QUrl(QStringLiteral("https://example.com/a.png")));
}

// No alt: the file name is the most useful label left.
TEST(MarkdownViewBrokenImageTest, EmptyAltFallsBackToFileName) {
  const QString out = ReplaceUnloadableImages(
      QStringLiteral("<img src=\"https://example.com/x/chart.svg\" alt=\"\">"),
      QString(), nullptr);
  EXPECT_EQ(out,
            QStringLiteral("<span class=\"img-missing\">chart.svg</span>"));
}

// The alt is re-escaped, and data-src is not mistaken for src.
TEST(MarkdownViewBrokenImageTest, EscapesAltAndIgnoresDataSrc) {
  const QString out = ReplaceUnloadableImages(
      QStringLiteral("<img data-src=\"local.png\" alt='a &lt;b&gt; > c' "
                     "src=\"http://example.com/p.png\">"),
      QString(), nullptr);
  EXPECT_EQ(out, QStringLiteral(
                     "<span class=\"img-missing\">a &lt;b&gt; &gt; c</span>"));
}

// Local images that load stay; missing, undecodable and outside-the-folder
// files are replaced.
TEST(MarkdownViewBrokenImageTest, ChecksLocalFiles) {
  QTemporaryDir base;
  QTemporaryDir other;
  ASSERT_TRUE(base.isValid() && other.isValid());
  QImage image(4, 4, QImage::Format_ARGB32);
  image.fill(Qt::red);
  ASSERT_TRUE(image.save(base.filePath(QStringLiteral("ok.png"))));
  ASSERT_TRUE(image.save(other.filePath(QStringLiteral("outside.png"))));
  {
    QFile file(base.filePath(QStringLiteral("fake.png")));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("not an image");
  }
  const QString outside =
      QUrl::fromLocalFile(other.filePath(QStringLiteral("outside.png")))
          .toString();
  const QString html = QStringLiteral(
                           "<img src=\"ok.png\">"
                           "<img alt=\"m\" src=\"missing.png\">"
                           "<img alt=\"f\" src=\"fake.png\">"
                           "<img alt=\"o\" src=\"%1\">")
                           .arg(outside);
  QVector<QUrl> failed;
  const QString out = ReplaceUnloadableImages(html, base.path(), &failed);
  EXPECT_EQ(out, QStringLiteral("<img src=\"ok.png\">"
                                "<span class=\"img-missing\">m</span>"
                                "<span class=\"img-missing\">f</span>"
                                "<span class=\"img-missing\">o</span>"));
  EXPECT_EQ(failed.size(), 3);
}

// Formula/Mermaid tokens, PNG data URIs and escaped tags in code stay as-is.
TEST(MarkdownViewBrokenImageTest, LeavesTokensDataUrisAndCodeAlone) {
  const QString html = QStringLiteral(
      "<img src=\"mj:f/abc\" width=\"3\" height=\"3\">"
      "<img src=\"data:image/png;base64,iVBORw0KGgo=\">"
      "<code>&lt;img src=\"https://example.com/a.png\"&gt;</code>");
  QVector<QUrl> failed;
  EXPECT_EQ(ReplaceUnloadableImages(html, QString(), &failed), html);
  EXPECT_TRUE(failed.isEmpty());
}

}  // namespace
