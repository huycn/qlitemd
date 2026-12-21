#ifndef FILE_MARKDOWN_MERMAID_SVG_CLEANUP_H_
#define FILE_MARKDOWN_MERMAID_SVG_CLEANUP_H_

#include <QString>

// Removes what QSvgRenderer cannot draw from Mermaid's output, and moves text
// positions back onto <text>.
//
// It drops <rect class="background"> without a size (painted as a black block),
// turns stroke-dasharray="0" into none (the line would not be drawn), and bakes
// x/y/dy of positioned tspans into <text> (Qt's QSvgTspan keeps only text and
// style, so labels would sit too high).
//
// Must run before CSS inlining, because rules such as text-anchor have to apply
// to the new <text> elements.
QString CleanSvg(const QString& svg);

// Inlines the CSS rules of <style> blocks into element attributes.
//
// QSvgRenderer ignores <style>, which holds nearly all of Mermaid's styling. It
// also prefers presentation attributes over style, the opposite of the CSS
// spec, so matching declarations are written as attributes too.
//
// A non-empty font_family is forced on every element. Mermaid writes "trebuchet
// ms",verdana,..., for which QSvgRenderer would pick a substitute that differs
// from the font used for measuring. Empty means no change.
QString InlineSvgCss(const QString& svg, const QString& font_family);

// Expands marker-start and marker-end at the end points into plain <g>
// elements, then removes the <marker> definitions.
//
// QSvgRenderer does not draw markers. It paints the definition's path at the
// origin instead, and removing only the definition leaves a dangling reference
// that hides the whole path. Must run after CSS inlining: arrow colours come
// from class rules (a sequence <line> has stroke="none" as its attribute), so
// running earlier would make the arrows invisible.
QString InlineSvgMarkers(const QString& svg);

#endif  // FILE_MARKDOWN_MERMAID_SVG_CLEANUP_H_
