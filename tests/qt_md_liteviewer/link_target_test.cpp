#include "link_target.h"

#include <QDir>
#include <QUrl>

#include <gtest/gtest.h>

#include "document_files.h"

namespace {

// Absolute path under the file-system root, so tests pass on Windows too.
QString P(const QString& relative) {
  return NormalizePath(QDir::rootPath() + relative);
}

// file:// URL for a path under the root.
QString F(const QString& relative) {
  return QUrl::fromLocalFile(P(relative)).toString();
}

const QString kCurrentRelative = QStringLiteral("docs/guide/index.md");

LinkTarget Classify(const QString& url) {
  return ClassifyLink(QUrl(url), P(kCurrentRelative));
}

}  // namespace

TEST(ClassifyLink, WebAndMailLinksGoExternal) {
  for (const QString& url : {QStringLiteral("https://example.com/x"),
                             QStringLiteral("http://example.com"),
                             QStringLiteral("HTTPS://example.com"),
                             QStringLiteral("mailto:someone@example.com")}) {
    const LinkTarget target = Classify(url);
    EXPECT_EQ(target.action, LinkAction::kOpenExternal) << url.toStdString();
    EXPECT_EQ(target.url, QUrl(url));
  }
}

TEST(ClassifyLink, ResolvedFragmentOnlyLinkScrollsInPlace) {
  // The renderer resolves "#setup" against the document's directory.
  const LinkTarget target = Classify(
      QUrl::fromLocalFile(P(QStringLiteral("docs/guide")) + QLatin1Char('/'))
          .toString() +
      QStringLiteral("#setup"));
  EXPECT_EQ(target.action, LinkAction::kScrollToAnchor);
  EXPECT_EQ(target.anchor, QStringLiteral("setup"));
}

TEST(ClassifyLink, RelativeFragmentOnlyLinkScrollsInPlace) {
  const LinkTarget target = Classify(QStringLiteral("#setup"));
  EXPECT_EQ(target.action, LinkAction::kScrollToAnchor);
  EXPECT_EQ(target.anchor, QStringLiteral("setup"));
}

TEST(ClassifyLink, SameFileWithFragmentScrollsInPlace) {
  const LinkTarget target =
      Classify(F(kCurrentRelative) + QStringLiteral("#usage"));
  EXPECT_EQ(target.action, LinkAction::kScrollToAnchor);
  EXPECT_EQ(target.anchor, QStringLiteral("usage"));
}

TEST(ClassifyLink, OtherMarkdownFileOpensWithAnchor) {
  const LinkTarget target = Classify(
      F(QStringLiteral("docs/api/Reference.MD")) + QStringLiteral("#types"));
  EXPECT_EQ(target.action, LinkAction::kOpenMarkdown);
  EXPECT_EQ(target.path, P(QStringLiteral("docs/api/Reference.MD")));
  EXPECT_EQ(target.anchor, QStringLiteral("types"));
}

TEST(ClassifyLink, RelativeMarkdownLinkResolvesAgainstDocumentDir) {
  const LinkTarget target = Classify(QStringLiteral("../api/ref.markdown"));
  EXPECT_EQ(target.action, LinkAction::kOpenMarkdown);
  EXPECT_EQ(target.path, P(QStringLiteral("docs/api/ref.markdown")));
  EXPECT_TRUE(target.anchor.isEmpty());
}

TEST(ClassifyLink, SameFileWithoutFragmentReopens) {
  const LinkTarget target = Classify(F(kCurrentRelative));
  EXPECT_EQ(target.action, LinkAction::kOpenMarkdown);
  EXPECT_EQ(target.path, P(kCurrentRelative));
}

TEST(ClassifyLink, OtherFilesAndSchemesAreIgnored) {
  for (const QString& url :
       {F(QStringLiteral("docs/guide/manual.pdf")),
        F(QStringLiteral("docs/guide/image.png")) + QStringLiteral("#x"),
        QStringLiteral("ftp://example.com/a.md"),
        QStringLiteral("javascript:alert(1)")}) {
    EXPECT_EQ(Classify(url).action, LinkAction::kIgnore) << url.toStdString();
  }
}

TEST(ClassifyLink, FragmentWithoutDocumentIsIgnored) {
  const LinkTarget target = ClassifyLink(QUrl(QStringLiteral("#x")), QString());
  EXPECT_EQ(target.action, LinkAction::kIgnore);
}
