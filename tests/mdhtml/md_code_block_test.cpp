#include <map>
#include <string>
#include <string_view>

#include <gtest/gtest.h>

#include "md_assembler.h"
#include "md_highlight.h"
#include "md_parser.h"

// Code block markup: the frame, the copy link, line-number rows and the
// escaping round trip through md4c and highlight.js.

namespace {

using CopyTable = std::map<std::string, std::string>;

std::string Render(std::string_view markdown, bool line_numbers = false,
                   CopyTable* copies = nullptr) {
  MdAssembleOptions options;
  options.code_line_numbers = line_numbers;
  options.highlight = [](std::string_view code, std::string_view language) {
    return MdHighlightCode(code, language, nullptr);
  };
  MdCodeBlockSink sink;
  if (copies != nullptr) {
    sink = [copies](std::string_view id, std::string_view,
                    std::string_view code) {
      (*copies)[std::string(id)] = std::string(code);
    };
  }
  return AssembleMarkdown(
      ParseMarkdown(markdown, false),
      [](MdRenderKind, std::string_view, std::string_view, bool) {
        return std::string();
      },
      sink, {}, options);
}

bool Contains(const std::string& text, std::string_view part) {
  return text.find(part) != std::string::npos;
}

int Count(std::string_view text, std::string_view part) {
  int count = 0;
  for (std::size_t at = text.find(part); at != std::string_view::npos;
       at = text.find(part, at + part.size())) {
    ++count;
  }
  return count;
}

}  // namespace

TEST(MdCodeBlockTest, LanguageClassOnlyWhenDeclared) {
  EXPECT_TRUE(Contains(Render("```cpp\nclass Widget {};\n```\n"),
                       "class=\"language-cpp\""));
  // The header says "text", but <code> gets no made-up language class.
  const std::string plain = Render("```\nplain\n```\n");
  EXPECT_TRUE(Contains(plain, "<pre><code>")) << plain;
  EXPECT_TRUE(Contains(plain, "<span class=\"code-lang\">text")) << plain;
}

TEST(MdCodeBlockTest, CodeStaysEscaped) {
  const std::string html =
      Render("```cpp\nif (a < b && c > d) { x = 'y'; }\n```\n");
  EXPECT_TRUE(Contains(html, "&lt;")) << html;
  EXPECT_TRUE(Contains(html, "&amp;&amp;")) << html;
  EXPECT_FALSE(Contains(html, "a < b")) << html;
  EXPECT_FALSE(Contains(html, "apos;")) << html;
}

// md4c escapes once and the highlighter unescapes and escapes again: an
// entity written in the source must not be decoded twice.
TEST(MdCodeBlockTest, EntitiesRoundTrip) {
  const std::string html = Render("```\na &amp;lt; b\nA & B\n```\n");
  EXPECT_TRUE(Contains(html, "&amp;amp;lt;")) << html;
  EXPECT_TRUE(Contains(html, "A &amp; B")) << html;
}

TEST(MdCodeBlockTest, EmptyHighlightFallsBackToEscapedSource) {
  const std::string html =
      AssembleMarkdown(ParseMarkdown("```cpp\na < b;\n```\n", false),
                       [](MdRenderKind, std::string_view, std::string_view,
                          bool) { return std::string(); },
                       {}, {}, {});
  EXPECT_TRUE(Contains(html, "a &lt; b;")) << html;
}

TEST(MdCodeBlockTest, RawHtmlPassesButStrayAngleIsEscaped) {
  const std::string html = Render("up<br>down a < b\n");
  EXPECT_TRUE(Contains(html, "<br>")) << html;
  EXPECT_TRUE(Contains(html, "a &lt; b")) << html;
}

// Raw inline HTML passes through, so an unclosed <pre><code> in the text must
// not match up to the </code></pre> of a later real block.
TEST(MdCodeBlockTest, StrayInlinePreCodeDoesNotSwallowLaterBlocks) {
  const std::string html =
      Render("text <pre><code> tail\n\n```cpp\nint a;\n```\n");
  EXPECT_TRUE(Contains(html, "class=\"language-cpp\"")) << html;
  EXPECT_TRUE(Contains(html, "<span class=\"ty\">int</span>")) << html;
  EXPECT_FALSE(Contains(html, "tail&lt;/p&gt;")) << html;
}

TEST(MdCodeBlockTest, UnclosedFenceAndEmptyInput) {
  EXPECT_TRUE(Contains(Render("```cpp\nint a;\n"), "</code></pre>"));
  EXPECT_FALSE(Contains(Render(""), "<pre>"));
}

// Each block has its own copy id, in order, mapped to the raw source.
TEST(MdCodeBlockTest, CopyIdsAreUniqueAndOrdered) {
  CopyTable copies;
  const std::string html =
      Render("```cpp\nfirst\n```\n\n```python\nsecond\n```\n", false, &copies);
  EXPECT_EQ(copies, CopyTable({{"0", "first\n"}, {"1", "second\n"}}));
  EXPECT_TRUE(Contains(html, "href=\"copy:0\"")) << html;
  EXPECT_TRUE(Contains(html, "href=\"copy:1\"")) << html;
  // The link does not depend on the host passing a sink.
  EXPECT_TRUE(Contains(Render("```\nx\n```\n"), "href=\"copy:0\""));
}

TEST(MdCodeBlockTest, LineNumbersEmitNumberedRows) {
  const char* const source = "```cpp\nint a = 1;\nint b = 2;\n```\n";
  EXPECT_FALSE(Contains(Render(source), "md-code"));

  CopyTable copies;
  const std::string html = Render(source, true, &copies);
  EXPECT_TRUE(Contains(html, "<table class=\"md-code\">")) << html;
  EXPECT_TRUE(Contains(html, "md-code-ln\">1<")) << html;
  EXPECT_TRUE(Contains(html, "md-code-ln\">2<")) << html;
  EXPECT_EQ(Count(html, "<tr>"), 2) << html;
  EXPECT_TRUE(Contains(html, "<span class=\"ty\">int</span>")) << html;
  EXPECT_TRUE(Contains(html, "href=\"copy:0\"")) << html;
  EXPECT_EQ(copies["0"], "int a = 1;\nint b = 2;\n");
}

// A blank row keeps a non-breaking space, or it would collapse.
TEST(MdCodeBlockTest, LineNumbersKeepBlankRows) {
  const std::string html = Render("```cpp\nint a;\n\nint b;\n```\n", true);
  EXPECT_EQ(Count(html, "<tr>"), 3) << html;
  EXPECT_TRUE(Contains(html, "&#160;")) << html;

  EXPECT_FALSE(Contains(Render("```\n```\n", true), "md-code-ln"));
  EXPECT_EQ(Count(Render("```\n\n```\n", true), "<tr>"), 1);
}

// A token spanning two lines is split per row; each cell stays well formed.
TEST(MdCodeBlockTest, LineNumbersKeepSpansBalancedPerCell) {
  const std::string html =
      Render("```cpp\n/* first\nsecond */ int a = 1;\n```\n", true);
  const std::string marker = "<td class=\"md-code-line\">";
  int cells = 0;
  for (std::size_t at = html.find(marker); at != std::string::npos;
       at = html.find(marker, at)) {
    const std::size_t start = at + marker.size();
    const std::size_t end = html.find("</td>", start);
    ASSERT_NE(end, std::string::npos);
    const std::string cell = html.substr(start, end - start);
    EXPECT_EQ(Count(cell, "<span"), Count(cell, "</span>")) << cell;
    at = end;
    ++cells;
  }
  EXPECT_EQ(cells, 2) << html;
}
