#include "mermaid_svg_cleanup.h"

#include <QString>

#include <gtest/gtest.h>

// Checks both post-processing steps. They map strings to strings, so each
// detail can be asserted in milliseconds. How the result looks is a matter of
// pixels; these tests pin what would silently give odd diagrams, such as baked
// positions and where arrows are inserted.
namespace {

// Mermaid puts the real baseline on positioned tspans in em units, but Qt's
// QSvgTspan keeps only text and style: labels sit too high unless it is baked
// in.
TEST(MermaidSvgCleanupTest, BakesTspanPositionIntoText) {
  const QString svg = QStringLiteral(
      "<svg><text y=\"-10.1\">"
      "<tspan class=\"text-outer-tspan row\" x=\"0\" y=\"-0.1em\" dy=\"1.1em\">"
      "<tspan class=\"text-inner-tspan\">A</tspan>"
      "</tspan></text></svg>");

  const QString out = CleanSvg(svg);

  // -0.1em + 1.1em = 1em = 16px (x/y are absolute, dy adds up).
  EXPECT_TRUE(out.contains(QStringLiteral("y=\"16\""))) << out.toStdString();
  // The line tspan's class moves to <text>, since CSS may select it.
  EXPECT_TRUE(out.contains(QStringLiteral("text-outer-tspan")))
      << out.toStdString();
  // Runs are flattened: Qt accepts tspans only as direct children of <text>;
  // nesting gives "Could not add child element ... types are incorrect".
  EXPECT_FALSE(out.contains(QStringLiteral("</tspan></tspan")))
      << out.toStdString();
  // The space between runs is at the start of the next run, and Qt's default
  // whitespace mode drops it.
  EXPECT_TRUE(out.contains(QStringLiteral("xml:space=\"preserve\"")))
      << out.toStdString();
}

// Leaf lines, such as actor names in a sequence diagram, must keep their outer
// tspan: CSS selects "text.actor>tspan", and without that level the names fall
// back to the box's fill colour.
TEST(MermaidSvgCleanupTest, KeepsTspanShellForLeafRows) {
  const QString svg = QStringLiteral(
      "<svg><text class=\"actor actor-box\" x=\"75\" y=\"201.5\">"
      "<tspan x=\"75\" dy=\"0\">Alice</tspan></text></svg>");

  const QString out = CleanSvg(svg);

  EXPECT_TRUE(out.contains(QStringLiteral("<tspan>Alice</tspan>")))
      << out.toStdString();
  EXPECT_TRUE(out.contains(QStringLiteral("y=\"201.5\""))) << out.toStdString();
}

// QSvgRenderer paints a <rect class="background"> without a size as a black
// block, and reads stroke-dasharray="0" as zero-length dashes, so the line is
// not drawn at all.
TEST(MermaidSvgCleanupTest, DropsBackgroundRectsAndFixesDashArray) {
  const QString svg = QStringLiteral(
      "<svg><rect class=\"background\" style=\"stroke: none\"></rect>"
      "<path stroke-dasharray=\"0\" d=\"M0,0 L1,1\"></path></svg>");

  const QString out = CleanSvg(svg);

  EXPECT_FALSE(out.contains(QStringLiteral("class=\"background\"")))
      << out.toStdString();
  EXPECT_TRUE(out.contains(QStringLiteral("stroke-dasharray=\"none\"")))
      << out.toStdString();
}

// Marker expansion: the geometry follows the marker's own definition (viewBox
// to markerWidth scale, refX/refY on the end point), and the new <g> must be a
// sibling of the shape, since SVG does not draw it inside <path>.
TEST(MermaidSvgCleanupTest, ExpandsMarkerEndIntoASiblingGroup) {
  const QString svg = QStringLiteral(
      "<svg><defs>"
      "<marker id=\"a\" viewBox=\"0 0 10 10\" refX=\"5\" refY=\"5\""
      " markerWidth=\"8\" markerHeight=\"8\" markerUnits=\"userSpaceOnUse\""
      " orient=\"auto\"><path d=\"M 0 0 L 10 5 L 0 10 z\"></path></marker>"
      "</defs><path d=\"M0,0 L100,0\" marker-end=\"url(#a)\"></path></svg>");

  const QString out = InlineSvgMarkers(svg);

  EXPECT_FALSE(out.contains(QStringLiteral("<marker"))) << out.toStdString();
  EXPECT_FALSE(out.contains(QStringLiteral("marker-end"))) << out.toStdString();
  EXPECT_TRUE(out.contains(QStringLiteral("scale(0.8, 0.8)")))
      << out.toStdString();
  EXPECT_TRUE(out.contains(QStringLiteral("translate(-5, -5)")))
      << out.toStdString();

  const int path_end = out.indexOf(QStringLiteral("</path>"));
  const int arrow = out.indexOf(QStringLiteral("<g transform="));
  ASSERT_GE(path_end, 0);
  EXPECT_GT(arrow, path_end) << out.toStdString();
}

// When a shape is not self-closing and has children (<title>, comments), they
// and the closing tag must stay as they are, with the arrow after the closing
// tag. That Mermaid now writes only self-closing shapes is no contract.
TEST(MermaidSvgCleanupTest, ShapeWithChildContentKeepsItAndArrowFollows) {
  const QString svg = QStringLiteral(
      "<svg><defs>"
      "<marker id=\"a\" refX=\"0\" refY=\"0\" orient=\"auto\">"
      "<path d=\"M0,0 L5,5 z\"></path></marker>"
      "</defs><path d=\"M0,0 L100,0\" marker-end=\"url(#a)\">"
      "<title>tip</title></path></svg>");

  const QString out = InlineSvgMarkers(svg);

  EXPECT_TRUE(out.contains(QStringLiteral("<title>tip</title></path>")))
      << out.toStdString();
  const int close = out.indexOf(QStringLiteral("</path>"));
  const int arrow = out.indexOf(QStringLiteral("<g transform="));
  ASSERT_GE(close, 0) << out.toStdString();
  EXPECT_GT(arrow, close) << out.toStdString();
}

// A start arrow uses the path's direction of travel; only
// orient="auto-start-reverse" turns it by 180 degrees. Turning it wrongly draws
// it on the other side of the path, as once happened to inheritance triangles
// in class diagrams.
TEST(MermaidSvgCleanupTest, StartMarkerUsesPathDirection) {
  const QString svg = QStringLiteral(
      "<svg><defs>"
      "<marker id=\"a\" refX=\"0\" refY=\"0\" orient=\"auto\">"
      "<path d=\"M0,0 L5,5 z\"></path></marker>"
      "<marker id=\"b\" refX=\"0\" refY=\"0\" orient=\"auto-start-reverse\">"
      "<path d=\"M0,0 L5,5 z\"></path></marker>"
      "</defs><path d=\"M0,0 L0,100\" marker-start=\"url(#a)\"></path>"
      "<path d=\"M0,0 L0,100\" marker-start=\"url(#b)\"></path></svg>");

  const QString out = InlineSvgMarkers(svg);

  // A path straight down: auto gives 90 degrees, auto-start-reverse adds 180
  // for 270 (the same angle as -90; atan2 just has a different range).
  EXPECT_TRUE(out.contains(QStringLiteral("rotate(90)"))) << out.toStdString();
  EXPECT_TRUE(out.contains(QStringLiteral("rotate(270)"))) << out.toStdString();
}

// marker-mid: one marker per inner vertex, along the bisector given by the sum
// of the incoming and outgoing unit vectors.
TEST(MarkerMidTest, EmitsAtEveryInteriorVertex) {
  const QString svg = QStringLiteral(
      "<svg><defs>"
      "<marker id=\"a\" refX=\"0\" refY=\"0\" orient=\"auto\">"
      "<path d=\"M0,0 L5,5 z\"></path></marker>"
      "</defs><polyline points=\"0,0 100,0 100,100\""
      " marker-mid=\"url(#a)\"></polyline></svg>");

  const QString out = InlineSvgMarkers(svg);

  // Inner vertex (100,0): in (100,0), out (0,100), so the sum points at 45
  // degrees.
  EXPECT_TRUE(out.contains(QStringLiteral("rotate(45)"))) << out.toStdString();
  // References and definitions are all gone, leaving no dangling marker.
  EXPECT_FALSE(out.contains(QStringLiteral("marker-mid"))) << out.toStdString();
  EXPECT_FALSE(out.contains(QStringLiteral("<marker"))) << out.toStdString();
}

// A viewBox that does not start at 0: refX/refY share the content's
// coordinates, so the alignment is only -ref. The vb translation cancels out
// and only its scale counts. Adding it would shift the marker by -scale * vb
// (here the wrong translate(-45, -25)).
TEST(MarkerViewBoxOriginTest, NonZeroOriginOnlyScales) {
  const QString svg = QStringLiteral(
      "<svg><defs>"
      "<marker id=\"a\" viewBox=\"20 10 10 10\" refX=\"25\" refY=\"15\""
      " markerWidth=\"8\" markerHeight=\"8\" markerUnits=\"userSpaceOnUse\""
      " orient=\"auto\"><path d=\"M 20 10 L 30 15 L 20 20 z\"></path></marker>"
      "</defs><path d=\"M0,0 L100,0\" marker-end=\"url(#a)\"></path></svg>");

  const QString out = InlineSvgMarkers(svg);

  EXPECT_TRUE(out.contains(QStringLiteral("scale(0.8, 0.8)")))
      << out.toStdString();
  EXPECT_TRUE(out.contains(QStringLiteral("translate(-25, -15)")))
      << out.toStdString();
  EXPECT_FALSE(out.contains(QStringLiteral("translate(-45, -25)")))
      << out.toStdString();
}

// ---------- InlineSvgCss cascade ----------

// Inline style beats normal rules: a fill in the element's own style must not
// be overridden by a normal rule from <style>.
TEST(MermaidCssInlinerTest, InlineStyleBeatsNormalRules) {
  const QString svg = QStringLiteral(
      "<svg><style>rect.node { fill: red; }</style>"
      "<rect class=\"node\" style=\"fill: blue\"></rect></svg>");

  const QString out = InlineSvgCss(svg, QString());

  // fill is also written as an attribute, because QSvgRenderer reads
  // attributes, not style.
  EXPECT_TRUE(out.contains(QStringLiteral("fill=\"blue\"")))
      << out.toStdString();
  EXPECT_FALSE(out.contains(QStringLiteral("red"))) << out.toStdString();
}

// The one exception: a rule's !important beats a normal inline declaration.
TEST(MermaidCssInlinerTest, RuleImportantBeatsInlineNormal) {
  const QString svg = QStringLiteral(
      "<svg><style>rect.node { fill: red !important; }</style>"
      "<rect class=\"node\" style=\"fill: blue\"></rect></svg>");

  const QString out = InlineSvgCss(svg, QString());

  EXPECT_FALSE(out.contains(QStringLiteral("blue"))) << out.toStdString();
}

// Within one style, !important comes before order: a later normal declaration
// must not replace an earlier important one. The old code let the last one win
// and gave "fill: green", unlike browsers.
TEST(MermaidCssInlinerTest, ImportantBeatsLaterNormalInSameStyle) {
  // A rule is needed, even if it matches nothing: without <style>, InlineSvgCss
  // returns its input and never parses inline styles.
  const QString svg = QStringLiteral(
      "<svg><style>.dummy { fill: red; }</style>"
      "<rect style=\"fill: blue !important; fill: green\"></rect></svg>");

  const QString out = InlineSvgCss(svg, QString());

  EXPECT_TRUE(out.contains(QStringLiteral("fill=\"blue\"")))
      << out.toStdString();
  EXPECT_TRUE(out.contains(QStringLiteral("!important"))) << out.toStdString();
  EXPECT_FALSE(out.contains(QStringLiteral("green"))) << out.toStdString();
}

TEST(MermaidCssInlinerTest, InlineImportantIsTheCeiling) {
  const QString svg = QStringLiteral(
      "<svg><style>rect.node { fill: red !important; }</style>"
      "<rect class=\"node\" style=\"fill: blue !important\"></rect></svg>");

  const QString out = InlineSvgCss(svg, QString());

  // A style attribute has specificity (1,0,0,0), the highest in the author
  // origin, so even an external !important cannot override its !important.
  EXPECT_TRUE(out.contains(QStringLiteral("fill=\"blue\"")))
      << out.toStdString();
  EXPECT_FALSE(out.contains(QStringLiteral("red"))) << out.toStdString();
}

// Specificity decides first, document order only among equals: the class rule
// must beat the tag rule.
TEST(MermaidCssInlinerTest, SpecificityBeatsDocumentOrder) {
  const QString svg = QStringLiteral(
      "<svg><style>rect { fill: green; } .node { fill: red; }</style>"
      "<rect class=\"node\"></rect></svg>");

  const QString out = InlineSvgCss(svg, QString());

  EXPECT_FALSE(out.contains(QStringLiteral("green"))) << out.toStdString();
}

}  // namespace
