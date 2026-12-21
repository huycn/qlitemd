#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "md_assembler.h"
#include "md_parser.h"

// Heading anchors. The element id is plain ASCII because litehtml rewrites
// ids while parsing; the readable slug goes to data-md-slug.

namespace {

struct HeadingDocument {
  std::vector<std::pair<std::string, std::string>> anchors;  // slug, id
  std::vector<MdHeading> outline;
  std::string html;
};

HeadingDocument Render(std::string_view markdown) {
  HeadingDocument document;
  MdAssembleOptions options;
  options.outline = [&document](const MdHeading& heading) {
    document.outline.push_back(heading);
  };
  document.html = AssembleMarkdown(
      ParseMarkdown(markdown, false),
      [](MdRenderKind, std::string_view, std::string_view, bool) {
        return std::string();
      },
      {},
      [&document](std::string_view slug, std::string_view id) {
        document.anchors.emplace_back(slug, id);
      },
      options);
  return document;
}

std::string SlugOf(std::string_view markdown) {
  const HeadingDocument document = Render(markdown);
  return document.anchors.empty() ? std::string() : document.anchors[0].first;
}

using Anchors = std::vector<std::pair<std::string, std::string>>;

}  // namespace

TEST(MdHeadingTest, SlugFollowsGithubFlavor) {
  EXPECT_EQ(SlugOf("## Hello, World! (v2)\n"), "hello-world-v2");
  EXPECT_EQ(SlugOf("## Hello `world`\n"), "hello-world");
  // "&" is dropped as punctuation; each space around it becomes a dash.
  EXPECT_EQ(SlugOf("## A & B\n"), "a--b");
}

// The third heading must avoid the explicit "Foo-1", not just count "Foo".
TEST(MdHeadingTest, DuplicateSuffixAvoidsExplicitSlug) {
  EXPECT_EQ(Render("## Foo\n\n## Foo-1\n\n## Foo\n").anchors,
            Anchors({{"foo", "h-0"}, {"foo-1", "h-1"}, {"foo-2", "h-2"}}));
}

TEST(MdHeadingTest, SinkReportsSlugToIdInOrder) {
  const HeadingDocument document = Render("# Top\n\n### 跳转\n\n### Top\n");
  EXPECT_EQ(document.anchors,
            Anchors({{"top", "h-0"}, {"跳转", "h-1"}, {"top-1", "h-2"}}));
  EXPECT_NE(document.html.find("<h3 id=\"h-1\" data-md-slug=\"跳转\">"),
            std::string::npos)
      << document.html;
}

TEST(MdHeadingTest, OutlineReportsLevelsTextAndAnchors) {
  const HeadingDocument document =
      Render("# Title\n\n### Sub `code`\n\n### Sub\n");
  ASSERT_EQ(document.outline.size(), 3u);
  EXPECT_EQ(document.outline[0].level, 1);
  EXPECT_EQ(document.outline[0].text, "Title");
  EXPECT_EQ(document.outline[1].level, 3);
  EXPECT_EQ(document.outline[1].text, "Sub code");
  EXPECT_EQ(document.outline[1].anchor, "sub-code");
  EXPECT_EQ(document.outline[2].anchor, "sub");
}

TEST(MdHeadingTest, DocumentWithoutHeadingsHasNoAnchors) {
  const HeadingDocument document = Render("hello\n\n- x\n");
  EXPECT_TRUE(document.anchors.empty());
  EXPECT_TRUE(document.outline.empty());
  EXPECT_EQ(document.html.find("data-md-slug"), std::string::npos)
      << document.html;
}
