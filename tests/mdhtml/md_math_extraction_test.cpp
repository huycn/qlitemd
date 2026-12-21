#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "md_assembler.h"
#include "md_parser.h"
#include "md_text.h"

// Which "$" starts a formula and which is plain text or code. The math pass
// runs before md4c, so it has to agree with CommonMark about where code
// blocks and paragraphs begin and end.

namespace {

struct MathDocument {
  std::vector<std::string> texes;
  std::vector<bool> displays;
  std::string html;
};

// Parses with math on and renders every formula as an <img data-tex="...">.
MathDocument Render(std::string_view markdown) {
  const MdParseResult parsed = ParseMarkdown(markdown, true);
  MathDocument document;
  for (const MdMathSegment& segment : parsed.segments) {
    document.texes.push_back(segment.tex);
    document.displays.push_back(segment.display);
  }
  document.html = AssembleMarkdown(
      parsed,
      [](MdRenderKind kind, std::string_view payload, std::string_view,
         bool) -> std::string {
        if (kind == MdRenderKind::Formula) {
          return "<img data-tex=\"" + EscapeHtml(payload) + "\">";
        }
        return {};
      },
      {}, {}, {});
  return document;
}

bool Contains(const std::string& text, std::string_view part) {
  return text.find(part) != std::string::npos;
}

using Texes = std::vector<std::string>;

}  // namespace

TEST(MdMathExtractionTest, DisplayBlockSpansLines) {
  const MathDocument doc = Render("$$\n\\int_0^1 x\\,dx\n$$\n");
  ASSERT_EQ(doc.texes.size(), 1u);
  EXPECT_TRUE(doc.displays[0]);
  EXPECT_EQ(Trim(doc.texes[0]), "\\int_0^1 x\\,dx");
  EXPECT_FALSE(Contains(doc.html, "$$")) << doc.html;
}

TEST(MdMathExtractionTest, DollarsInCodeAreNotFormulas) {
  const MathDocument doc =
      Render("```bash\nawk '{ print $1 }'\n```\n\ninline `$HOME` and $x$\n");
  EXPECT_EQ(doc.texes, Texes({"x"}));
  EXPECT_TRUE(Contains(doc.html, "print $1")) << doc.html;
  EXPECT_TRUE(Contains(doc.html, "$HOME")) << doc.html;
}

TEST(MdMathExtractionTest, MoneyAndEscapedDollarStayText) {
  const MathDocument doc =
      Render("From $5 to $10, and \\$y\\$ is literal too\n");
  EXPECT_TRUE(doc.texes.empty()) << doc.html;
  EXPECT_TRUE(Contains(doc.html, "$5 to $10")) << doc.html;
}

// An odd run of backslashes escapes the dollar; an even run is escaped
// backslashes followed by a real opening marker.
TEST(MdMathExtractionTest, BackslashParityDecidesTheOpenMarker) {
  EXPECT_EQ(Render("\\\\$x$ end\n").texes, Texes({"x"}));
  EXPECT_EQ(Render("\\\\\\\\$x$ end\n").texes, Texes({"x"}));
  EXPECT_TRUE(Render("\\\\\\$x$ end\n").texes.empty());
}

TEST(MdMathExtractionTest, DisplayCloseSkipsEscapedDollars) {
  const MathDocument doc = Render("$$a \\$$ b$$ after\n");
  EXPECT_EQ(doc.texes, Texes({"a \\$$ b"}));
  EXPECT_TRUE(Contains(doc.html, "after")) << doc.html;
}

TEST(MdMathExtractionTest, FailedFormulaFallsBackToSource) {
  const MdParseResult parsed = ParseMarkdown("see $\\frac{a}{b}$ here\n", true);
  const std::string html =
      AssembleMarkdown(parsed,
                       [](MdRenderKind, std::string_view, std::string_view,
                          bool) { return std::string(); },
                       {}, {}, {});
  EXPECT_TRUE(Contains(html, "math-src")) << html;
  EXPECT_TRUE(Contains(html, "\\frac{a}{b}")) << html;
}

TEST(MdMathExtractionTest, UnclosedDisplayBlockStaysText) {
  const MathDocument doc = Render("$$\nalone\n\nmore text below\n");
  EXPECT_TRUE(doc.texes.empty()) << doc.html;
  EXPECT_TRUE(Contains(doc.html, "more text below")) << doc.html;
}

// Placeholders are salted per call, so text that merely looks like one must
// survive, with formulas on or off.
TEST(MdMathExtractionTest, PlaceholderShapedUserTextStaysLiteral) {
  const MathDocument doc =
      Render("Literal @@mathjax-0@@ and @@mj-abc123-0@@, plus $x^2$.\n");
  EXPECT_EQ(doc.texes, Texes({"x^2"}));
  EXPECT_TRUE(Contains(doc.html, "@@mathjax-0@@")) << doc.html;
  EXPECT_TRUE(Contains(doc.html, "@@mj-abc123-0@@")) << doc.html;

  const MdParseResult off = ParseMarkdown("@@mj--0@@\n", false);
  const std::string html =
      AssembleMarkdown(off,
                       [](MdRenderKind, std::string_view, std::string_view,
                          bool) { return std::string(); },
                       {}, {}, {});
  EXPECT_TRUE(Contains(html, "@@mj--0@@")) << html;
}

TEST(MdMathExtractionTest, IndentedCodeDollarsStayLiteral) {
  const MathDocument doc =
      Render("intro\n\n    cost $5 and $10 total\n\nend $x$ here.\n");
  EXPECT_EQ(doc.texes, Texes({"x"}));
  EXPECT_TRUE(Contains(doc.html, "cost $5 and $10 total")) << doc.html;
}

// A closing fence needs the opening character and at least its length.
TEST(MdMathExtractionTest, FenceCloseMustBeAtLeastAsLong) {
  const MathDocument doc =
      Render("````\n$x$\n```\n$y$\n````\n\nend $z$ here.\n");
  EXPECT_EQ(doc.texes, Texes({"z"}));
  EXPECT_TRUE(Contains(doc.html, "$x$")) << doc.html;
  EXPECT_TRUE(Contains(doc.html, "$y$")) << doc.html;
}

TEST(MdMathExtractionTest, IndentedContinuationStillExtractsFormulas) {
  EXPECT_EQ(Render("first line\n    continued $y$ end\n").texes, Texes({"y"}));
  EXPECT_EQ(Render("- item\n    continuation $x$\n").texes, Texes({"x"}));
  // A quote with text allows lazy continuation.
  EXPECT_EQ(Render("> quote\n    code $x$\n").texes, Texes({"x"}));
  // After nothing, "=====" is a paragraph, not a Setext underline.
  EXPECT_EQ(Render("=====\n    code $x$\n").texes, Texes({"x"}));
}

// "```" inside an indented code block is content; it must not toggle the
// fence state for the text below.
TEST(MdMathExtractionTest, IndentedFenceLinesAreCodeContent) {
  const MathDocument doc =
      Render("intro\n\n    ```py\n    $x$\n    ```\n\nend $y$ here.\n");
  EXPECT_EQ(doc.texes, Texes({"y"}));
  EXPECT_TRUE(Contains(doc.html, "$x$")) << doc.html;
}

TEST(MdMathExtractionTest, IndentedCodeThenFenceStillWorks) {
  EXPECT_EQ(
      Render("intro\n\n    indented\n```py\n$x$\n```\nend $y$ here.\n").texes,
      Texes({"y"}));
}

// These blocks end the paragraph, so the indented line after them is code.
TEST(MdMathExtractionTest, FinishedBlocksAllowIndentedCode) {
  const char* const prefixes[] = {
      "# Title\n",
      "intro\n\n---\n",
      "Title\n===\n",
      ">\n",
  };
  for (const char* prefix : prefixes) {
    const MathDocument doc =
        Render(std::string(prefix) + "    code $x$\n\nend $y$ here.\n");
    EXPECT_EQ(doc.texes, Texes({"y"})) << prefix;
    EXPECT_TRUE(Contains(doc.html, "$x$")) << prefix << doc.html;
  }
}
