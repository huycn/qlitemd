#include "mermaid_svg_cleanup.h"

#include <algorithm>
#include <cmath>

#include <QHash>
#include <QPointF>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QVector>

#include "html_escape.h"

namespace {

// Mermaid's default font size, fixed in its theme CSS; em units on tspans use
// it.
constexpr double kDefaultFontSize = 16.0;

// Attribute names are constants at every call site, so cache the regex by name:
// cleaning one diagram looks up attributes hundreds of times. One cache per
// worker thread avoids races on the QHash.
QString AttrOf(const QString& tag, const QString& name) {
  thread_local QHash<QString, QRegularExpression> pattern_cache;
  auto pattern = pattern_cache.constFind(name);
  if (pattern == pattern_cache.constEnd()) {
    pattern = pattern_cache.insert(
        name, QRegularExpression(
                  QStringLiteral("\\b%1\\s*=\\s*\"([^\"]*)\"").arg(name)));
  }
  const QRegularExpressionMatch match = pattern->match(tag);
  return match.hasMatch() ? match.captured(1) : QString();
}

// Parses an SVG <length>: plain numbers and em. Returns false for anything
// else, and the caller keeps its value.
bool ParseLen(const QString& value, double font_size, double* out) {
  static const QRegularExpression kLen(
      QStringLiteral("^\\s*(-?[\\d.]+)\\s*(em|px)?\\s*$"));
  const QRegularExpressionMatch match = kLen.match(value.trimmed());
  if (!match.hasMatch()) {
    return false;
  }
  const double v = match.captured(1).toDouble();
  *out = (match.captured(2) == QLatin1String("em")) ? v * font_size : v;
  return true;
}

bool ParseNumber(const QString& value, double* out) {
  bool ok = false;
  const double v = value.trimmed().toDouble(&ok);
  if (ok) {
    *out = v;
  }
  return ok;
}

// Drops positioning attributes and keeps the rest (class, font-weight,
// text-anchor).
QString StripPositionAttrs(const QString& tag) {
  // One alternation removes all four names; separate patterns would mean four
  // regexes per tag.
  static const QRegularExpression kPositionAttrs(
      QStringLiteral("\\s+(?:x|y|dx|dy)\\s*=\\s*\"[^\"]*\""));
  QString out = tag;
  out.remove(kPositionAttrs);
  return out;
}

// Returns a tag's attribute string without "<name" and the closing ">" or "/>".
// Storing attributes only avoids invalid output like "<tspan<tspan ...".
QString TagAttrs(const QString& tag) {
  const int start = tag.indexOf(QChar(' '));
  if (start < 0) {
    return QString();
  }
  const int end = tag.lastIndexOf(QChar('>'));
  if (end <= start) {
    return QString();
  }
  return tag.mid(start, end - start);
}

// Merges the attributes of two opening tags in order; the second wins. Plain
// concatenation could repeat an attribute, which is an XML error.
QString MergeTags(const QString& base_tag, const QString& over_tag) {
  QStringList order;
  QHash<QString, QString> attrs;
  static const QRegularExpression kAttr(
      QStringLiteral("([a-zA-Z_:][-\\w:.]*)\\s*=\\s*\"([^\"]*)\""));
  for (const QString& tag : {base_tag, over_tag}) {
    auto it = kAttr.globalMatch(tag);
    while (it.hasNext()) {
      const QRegularExpressionMatch match = it.next();
      const QString name = match.captured(1);
      if (!attrs.contains(name)) {
        order.append(name);
      } else if (name == QLatin1String("style")) {
        attrs[name] += QChar(';') + match.captured(2);
        continue;
      }
      attrs[name] = match.captured(2);
    }
  }
  QString out;
  for (const QString& name : order) {
    out += QChar(' ') + name + QStringLiteral("=\"") + attrs.value(name) +
           QChar('"');
  }
  return out;
}

// ---- Text positions ----
//
// Mermaid puts the real baseline on positioned tspans (<text y="-10.1"><tspan
// x="0" y="-0.1em" dy="1.1em">). In SVG x/y are absolute and dx/dy add up, but
// Qt's QSvgTspan stores none of the four and draws all tspans of a <text> on
// one line at the <text>'s own position. Without baking them in, labels sit
// about 24 units too high.

struct TextPos {
  double x = 0.0;
  double y = 0.0;
};

void AccumulateAttrs(const QString& tag, double font_size, TextPos* pos) {
  double v = 0.0;
  if (ParseLen(AttrOf(tag, QStringLiteral("x")), font_size, &v)) {
    pos->x = v;
  }
  if (ParseLen(AttrOf(tag, QStringLiteral("y")), font_size, &v)) {
    pos->y = v;
  }
  if (ParseLen(AttrOf(tag, QStringLiteral("dx")), font_size, &v)) {
    pos->x += v;
  }
  if (ParseLen(AttrOf(tag, QStringLiteral("dy")), font_size, &v)) {
    pos->y += v;
  }
}

double FontSizeOf(const QString& tag, double fallback) {
  double px = 0.0;
  if (ParseLen(AttrOf(tag, QStringLiteral("font-size")), fallback, &px) &&
      px > 0.0) {
    return px;
  }
  static const QRegularExpression kCss(
      QStringLiteral("font-size\\s*:\\s*([\\d.]+)\\s*(em|px)?"));
  const QRegularExpressionMatch match =
      kCss.match(AttrOf(tag, QStringLiteral("style")));
  if (match.hasMatch()) {
    const double v = match.captured(1).toDouble();
    return (match.captured(2) == QLatin1String("em")) ? v * fallback : v;
  }
  return fallback;
}

// Nested tspans keep only their style; the position is on <text> already.
QString StripNestedPositions(const QString& content) {
  static const QRegularExpression kTspan(QStringLiteral("<tspan\\b([^>]*)>"));
  QString out;
  int pos = 0;
  auto it = kTspan.globalMatch(content);
  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    out += content.mid(pos, match.capturedStart() - pos);
    pos = match.capturedEnd();
    out += QStringLiteral("<tspan") + StripPositionAttrs(match.captured(1)) +
           QChar('>');
  }
  out += content.mid(pos);
  return out;
}

struct RowSpan {
  QString open_tag;  // Attribute string only.
  QString content;
  QString raw;  // The whole piece, tspan tags included.
};

// Splits out the top-level tspans of a <text>: Mermaid writes one per line,
// with runs nested inside.
QVector<RowSpan> TopLevelTspans(const QString& inner) {
  // The first candidate also matches a self-closing <tspan .../>, because [^>]*
  // takes in the final slash; the endsWith("/>") below tells them apart.
  static const QRegularExpression kTag(
      QStringLiteral("<tspan\\b[^>]*/?>|</tspan>"));
  QVector<RowSpan> rows;
  int depth = 0;
  int content_start = -1;
  int row_start = -1;
  QString open_tag;
  auto it = kTag.globalMatch(inner);
  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    const QString token = match.captured(0);
    if (token.startsWith(QLatin1String("</"))) {
      if (depth == 0) {
        continue;
      }
      if (--depth == 0) {
        RowSpan row;
        row.open_tag = open_tag;
        row.content =
            inner.mid(content_start, match.capturedStart() - content_start);
        row.raw = inner.mid(row_start, match.capturedEnd() - row_start);
        rows.append(row);
      }
      continue;
    }
    if (token.endsWith(QLatin1String("/>"))) {
      if (depth == 0) {
        RowSpan row;
        row.open_tag = TagAttrs(token);
        row.raw = token;
        rows.append(row);
      }
      continue;
    }
    if (depth == 0) {
      row_start = match.capturedStart();
      content_start = match.capturedEnd();
      open_tag = TagAttrs(token);
    }
    ++depth;
  }
  return rows;
}

// The content of a line. Qt accepts tspans only as direct children of <text>;
// nesting gives "Could not add child element ... types are incorrect", so a
// line that contains runs is flattened. The outer tspan cannot simply go,
// though: CSS selects "text.actor>tspan", and without that level actor names
// fall back to the box's fill colour. So a leaf line gets wrapped.
QString RowBody(const RowSpan& row) {
  const QString body = StripNestedPositions(row.content);
  if (row.content.contains(QLatin1String("<tspan"))) {
    return body;
  }
  return QStringLiteral("<tspan") + StripPositionAttrs(row.open_tag) +
         QChar('>') + body + QStringLiteral("</tspan>");
}

QString BakeTextElement(const QString& open_tag, const QString& inner) {
  const double font_size = FontSizeOf(open_tag, kDefaultFontSize);
  TextPos base;
  AccumulateAttrs(open_tag, font_size, &base);
  const QString head = StripPositionAttrs(open_tag);

  // xml:space="preserve": Mermaid puts the space between runs at the start of
  // the next run (" " + content). Qt's default mode drops it, which turns
  // "+String name" into "+Stringname".
  const QString base_attrs = head + QStringLiteral(" xml:space=\"preserve\"");
  auto build_text = [&](const TextPos& pos, const QString& over_attrs,
                        const QString& body) {
    return QStringLiteral("<text") + MergeTags(base_attrs, over_attrs) +
           QStringLiteral(" x=\"%1\" y=\"%2\">").arg(pos.x).arg(pos.y) + body +
           QStringLiteral("</text>");
  };

  const QVector<RowSpan> rows = TopLevelTspans(inner);
  if (rows.isEmpty()) {
    return build_text(base, QString(), inner);
  }
  QString out;
  QString covered;
  for (const RowSpan& row : rows) {
    TextPos pos = base;
    if (!row.open_tag.isEmpty()) {
      AccumulateAttrs(row.open_tag, font_size, &pos);
    }
    out += build_text(pos, StripPositionAttrs(row.open_tag), RowBody(row));
    covered += row.raw;
  }
  // Fallback for text outside any tspan. Mermaid does not write that now, but
  // dropping it would silently lose text.
  QString residual = inner;
  residual.remove(covered);
  if (!residual.trimmed().isEmpty()) {
    out += build_text(base, QString(), residual);
  }
  return out;
}

QString BakeTextPositions(const QString& svg) {
  static const QRegularExpression kText(
      QStringLiteral("<text\\b([^>]*)>(.*?)</text>"),
      QRegularExpression::DotMatchesEverythingOption);
  QString out;
  int pos = 0;
  auto it = kText.globalMatch(svg);
  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    out += svg.mid(pos, match.capturedStart() - pos);
    pos = match.capturedEnd();
    out += BakeTextElement(match.captured(1), match.captured(2));
  }
  out += svg.mid(pos);
  return out;
}

// ---- Marker inlining ----
//
// Expands to <g transform="translate(end point) rotate(direction) scale(viewBox
// to viewport) translate(-refX,-refY)">content</g>. The geometry comes from the
// marker's own definition, not from a hard-coded triangle.

struct MarkerDef {
  QString attrs;  // Opening tag's attributes, inlined CSS included.
  QString content;
  double ref_x = 0.0;
  double ref_y = 0.0;
  double vb_w = 0.0;
  double vb_h = 0.0;
  bool has_view_box = false;
  double width = 3.0;  // markerWidth and markerHeight default to 3.
  double height = 3.0;
  bool stroke_units = true;  // markerUnits defaults to strokeWidth.
  bool auto_start_reverse = false;
};

QHash<QString, MarkerDef> ParseMarkers(const QString& svg) {
  static const QRegularExpression kMarker(
      QStringLiteral("<marker\\b([^>]*)>(.*?)</marker>"),
      QRegularExpression::DotMatchesEverythingOption);
  QHash<QString, MarkerDef> defs;
  auto it = kMarker.globalMatch(svg);
  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    const QString tag = match.captured(1);
    const QString id = AttrOf(tag, QStringLiteral("id"));
    if (id.isEmpty()) {
      continue;
    }
    MarkerDef def;
    // Keep as is: a marker has no x/y/dx/dy, and MarkerStyleAttrs drops id,
    // refX, refY, marker*, orient and the like when expanding.
    def.attrs = tag;
    def.content = match.captured(2);
    ParseNumber(AttrOf(tag, QStringLiteral("refX")), &def.ref_x);
    ParseNumber(AttrOf(tag, QStringLiteral("refY")), &def.ref_y);
    ParseNumber(AttrOf(tag, QStringLiteral("markerWidth")), &def.width);
    ParseNumber(AttrOf(tag, QStringLiteral("markerHeight")), &def.height);
    const QString units = AttrOf(tag, QStringLiteral("markerUnits"));
    def.stroke_units = units.isEmpty() || units == QLatin1String("strokeWidth");
    def.auto_start_reverse = AttrOf(tag, QStringLiteral("orient")) ==
                             QLatin1String("auto-start-reverse");

    static const QRegularExpression kViewBox(
        QStringLiteral("viewBox\\s*=\\s*\"([^\"]*)\""));
    const QRegularExpressionMatch vm = kViewBox.match(tag);
    if (vm.hasMatch()) {
      QStringList nums =
          vm.captured(1).split(QRegularExpression(QStringLiteral("[\\s,]+")));
      nums.removeAll(QString());
      if (nums.size() == 4) {
        def.vb_w = nums[2].toDouble();
        def.vb_h = nums[3].toDouble();
        def.has_view_box = def.vb_w > 0.0 && def.vb_h > 0.0;
      }
    }
    defs.insert(id, def);
  }
  return defs;
}

// End points: x1/y1/x2/y2 for <line>, coordinate pairs for <path> and
// <polyline>.
QVector<QPointF> ShapePoints(const QString& tag) {
  QVector<QPointF> pts;
  static const QRegularExpression kPair(
      QStringLiteral("(-?[\\d.]+)[,\\s]+(-?[\\d.]+)"));

  if (tag.startsWith(QLatin1String("<line"))) {
    double x1 = 0.0;
    double y1 = 0.0;
    double x2 = 0.0;
    double y2 = 0.0;
    if (ParseNumber(AttrOf(tag, QStringLiteral("x1")), &x1) &&
        ParseNumber(AttrOf(tag, QStringLiteral("y1")), &y1) &&
        ParseNumber(AttrOf(tag, QStringLiteral("x2")), &x2) &&
        ParseNumber(AttrOf(tag, QStringLiteral("y2")), &y2)) {
      pts.append(QPointF(x1, y1));
      pts.append(QPointF(x2, y2));
    }
    return pts;
  }

  const bool is_poly = tag.startsWith(QLatin1String("<polyline")) ||
                       tag.startsWith(QLatin1String("<polygon"));
  auto it = kPair.globalMatch(
      AttrOf(tag, is_poly ? QStringLiteral("points") : QStringLiteral("d")));
  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    pts.append(
        QPointF(match.captured(1).toDouble(), match.captured(2).toDouble()));
  }
  return pts;
}

double StrokeWidthOf(const QString& tag) {
  double width = 1.0;
  if (ParseNumber(AttrOf(tag, QStringLiteral("stroke-width")), &width)) {
    return width;
  }
  static const QRegularExpression kCss(
      QStringLiteral("stroke-width\\s*:\\s*([\\d.]+)"));
  const QRegularExpressionMatch match =
      kCss.match(AttrOf(tag, QStringLiteral("style")));
  if (match.hasMatch()) {
    return match.captured(1).toDouble();
  }
  return 1.0;
}

// Keeps style attributes only. An id would clash with other references, and
// marker*, viewBox and orient are already part of the transform.
QString MarkerStyleAttrs(const QString& tag) {
  static const QRegularExpression kDrop(QStringLiteral(
      "\\s+(id|refX|refY|markerWidth|markerHeight|markerUnits|orient|"
      "viewBox|preserveAspectRatio)\\s*=\\s*\"[^\"]*\""));
  QString out = tag;
  out.remove(kDrop);
  return out;
}

// anchor is the vertex that refX/refY aligns with. dir_in is the path's
// direction of travel there, for the start point too; only
// orient="auto-start-reverse" turns it by 180 degrees. Getting it wrong draws
// the arrow on the other side of the path.
QString EmitMarker(const MarkerDef& def, const QPointF& anchor,
                   const QPointF& dir_in, bool reverse, double stroke_width) {
  const double len = std::hypot(dir_in.x(), dir_in.y());
  if (len < 1e-6) {
    return QString();
  }
  const QPointF dir = dir_in / len;
  // MSVC's <cmath> has no M_PI.
  constexpr double kPi = 3.14159265358979323846;
  double angle = std::atan2(dir.y(), dir.x()) * 180.0 / kPi;
  if (reverse) {
    angle += 180.0;
  }

  double sx = 1.0;
  double sy = 1.0;
  // The alignment only needs -ref. refX/refY share the viewBox coordinates with
  // the marker's content, and in V(p) - V(ref) = scale * (p - ref) the viewBox
  // translation cancels out, leaving only its scale. Adding the vb origin would
  // shift the marker by -scale * vb.
  double tx = def.ref_x;
  double ty = def.ref_y;
  if (def.has_view_box) {
    sx = def.width / def.vb_w;
    sy = def.height / def.vb_h;
  }
  if (def.stroke_units) {
    sx *= stroke_width;
    sy *= stroke_width;
  }

  return QStringLiteral(
             "<g%1 transform=\"translate(%2, %3) rotate(%4) scale(%5, %6) "
             "translate(%7, %8)\">%9</g>")
      .arg(MarkerStyleAttrs(def.attrs))
      .arg(anchor.x())
      .arg(anchor.y())
      .arg(angle)
      .arg(sx)
      .arg(sy)
      .arg(-tx)
      .arg(-ty)
      .arg(def.content);
}

}  // namespace

QString CleanSvg(const QString& svg) {
  QString out = svg;

  // 1) Drop edgeLabel background rects: without a size QSvgRenderer paints them
  // as grey or black blocks.
  static const QRegularExpression kBgRect(
      QStringLiteral("<rect\\b(?=[^>]*\\bclass=\"background\")[^>]*>"
                     "\\s*(?:</rect>)?"),
      QRegularExpression::DotMatchesEverythingOption);
  out.replace(kBgRect, QString());

  // 2) Bake tspan positions into <text> (Qt ignores x/y/dy on tspans).
  out = BakeTextPositions(out);

  // 3) stroke-dasharray=0 makes QSvgRenderer draw nothing; Mermaid means a
  // solid line.
  out.replace(QStringLiteral("stroke-dasharray=\"0\""),
              QStringLiteral("stroke-dasharray=\"none\""));
  out.replace(QStringLiteral("stroke-dasharray:0;"),
              QStringLiteral("stroke-dasharray:none;"));
  out.replace(QStringLiteral("stroke-dasharray:0\""),
              QStringLiteral("stroke-dasharray:none\""));

  // Keep the marker definitions: InlineSvgMarkers still reads them, and it has
  // to run after CSS inlining.
  return out;
}

QString InlineSvgMarkers(const QString& svg) {
  const QHash<QString, MarkerDef> defs = ParseMarkers(svg);
  if (defs.isEmpty()) {
    return svg;
  }

  static const QRegularExpression kRef(QStringLiteral(
      "\\s+marker-(start|mid|end)\\s*=\\s*\"url\\(#([^\\)]+)\\)\""));
  static const QRegularExpression kShape(
      QStringLiteral("<(path|line|polyline|polygon)\\b[^>]*>"),
      QRegularExpression::DotMatchesEverythingOption);

  QString out;
  int pos = 0;
  auto it = kShape.globalMatch(svg);
  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    const QString tag = match.captured(0);
    if (!tag.contains(QLatin1String("marker-"))) {
      continue;
    }
    out += svg.mid(pos, match.capturedStart() - pos);
    pos = match.capturedEnd();

    QString cleaned = tag;
    QString arrows;
    const QVector<QPointF> pts = ShapePoints(tag);
    const double stroke_width = StrokeWidthOf(tag);

    auto ref_it = kRef.globalMatch(tag);
    while (ref_it.hasNext()) {
      const QRegularExpressionMatch ref = ref_it.next();
      const QString kind = ref.captured(1);
      const QString id = ref.captured(2);
      const bool start_side = kind == QLatin1String("start");
      // Without a definition just remove the reference, leaving no dangling
      // marker.
      if (!defs.contains(id) || pts.size() < 2) {
        continue;
      }
      if (start_side) {
        arrows +=
            EmitMarker(defs.value(id), pts.first(), pts.at(1) - pts.first(),
                       defs.value(id).auto_start_reverse, stroke_width);
      } else if (kind == QLatin1String("mid")) {
        // Inner vertices: one marker each, along the bisector of the incoming
        // and outgoing segments (in SVG, the sum of the two unit vectors).
        // auto-start-reverse acts like auto here. A full reversal sums to zero,
        // and EmitMarker draws nothing for zero length.
        for (int i = 1; i + 1 < pts.size(); ++i) {
          arrows += EmitMarker(
              defs.value(id), pts.at(i),
              (pts.at(i) - pts.at(i - 1)) + (pts.at(i + 1) - pts.at(i)), false,
              stroke_width);
        }
      } else if (kind == QLatin1String("end")) {
        arrows += EmitMarker(defs.value(id), pts.last(),
                             pts.last() - pts.at(pts.size() - 2), false,
                             stroke_width);
      }
    }
    cleaned.remove(kRef);
    out += cleaned;

    // The arrow must be a sibling of the shape: SVG does not draw it inside
    // <line> or <path>. The shape may have children (<title>, comments), so
    // copy them and the closing tag first and add the arrow after. A
    // self-closing tag is followed by the arrow directly.
    const QString close_tag =
        QStringLiteral("</") + match.captured(1) + QChar('>');
    if (!tag.trimmed().endsWith(QLatin1String("/>"))) {
      const int close_start = svg.indexOf(close_tag, pos);
      if (close_start >= 0) {
        out.append(svg.constData() + pos, close_start - pos);
        out += close_tag;
        pos = close_start + close_tag.size();
      }
    }
    out += arrows;
  }
  out += svg.mid(pos);

  // Remove the definitions, or QSvgRenderer paints them at the origin.
  static const QRegularExpression kMarkerDef(
      QStringLiteral("<marker\\b[^>]*>.*?</marker>"),
      QRegularExpression::DotMatchesEverythingOption);
  out.remove(kMarkerDef);
  return out;
}

namespace {

// Supports only the selectors Mermaid uses: #id, .class, tag, tag.class, plus
// the descendant and child (>) combinators. Pseudo-classes, attribute selectors
// and @ rules are skipped.
struct SimpleSelector {
  QString id;
  QString tag;
  QStringList classes;
};

struct SelectorPart {
  SimpleSelector sel;
  bool direct_child = false;  // '>' between this and the previous part.
};

struct ElementInfo {
  QString tag;
  QString id;
  QStringList classes;
};

struct CssRule {
  QVector<SelectorPart> chain;  // Ancestor to descendant.
  // Specificity (id, class, tag), summed over the chain. It decides between
  // rules for the same property, before document order.
  int spec_ids = 0;
  int spec_classes = 0;
  int spec_tags = 0;
  QHash<QString, QString> decls;
  QSet<QString> important;
};

bool ParseSimple(const QString& part, SimpleSelector* out) {
  if (part.isEmpty()) {
    return false;
  }
  if (part.contains(QChar(':')) || part.contains(QChar('[')) ||
      part.contains(QChar('+')) || part.contains(QChar('~')) ||
      part.contains(QChar('*'))) {
    return false;
  }

  int i = 0;
  const int n = part.size();
  while (i < n && (part[i].isLetterOrNumber() || part[i] == QChar('-'))) {
    ++i;
  }
  if (i > 0) {
    out->tag = part.left(i);
  }

  while (i < n) {
    const QChar c = part[i];
    if (c == QChar('#')) {
      ++i;
      const int start = i;
      while (i < n && (part[i].isLetterOrNumber() || part[i] == QChar('-') ||
                       part[i] == QChar('_'))) {
        ++i;
      }
      out->id = part.mid(start, i - start);
    } else if (c == QChar('.')) {
      ++i;
      const int start = i;
      while (i < n && (part[i].isLetterOrNumber() || part[i] == QChar('-') ||
                       part[i] == QChar('_'))) {
        ++i;
      }
      out->classes.append(part.mid(start, i - start));
    } else {
      return false;
    }
  }
  return true;
}

void ParseDecls(const QString& body, QHash<QString, QString>* decls,
                QSet<QString>* important) {
  // No SkipEmptyParts: Qt::SkipEmptyParts needs 5.14 and
  // QString::SkipEmptyParts is deprecated in 5.15, so empty parts are skipped
  // below. TODO: this splits at every ';', which breaks a quoted one (legal but
  // rare, as in content:"a;b"). Mermaid does not write that now; if it does,
  // scan with quote state.
  const QStringList parts = body.split(QChar(';'));
  for (const QString& p : parts) {
    const int colon = p.indexOf(QChar(':'));
    if (colon < 0) {
      continue;
    }
    const QString prop = p.left(colon).trimmed();
    QString value = p.mid(colon + 1).trimmed();
    if (prop.isEmpty() || value.isEmpty()) {
      continue;
    }
    bool is_important = false;
    if (value.endsWith(QStringLiteral("!important"), Qt::CaseInsensitive)) {
      value.chop(10);
      value = value.trimmed();
      is_important = true;
    }
    // Within a block, importance comes before order: a later normal declaration
    // cannot override an earlier !important one. Plain "last wins" would turn
    // "color:red !important; color:blue" into blue.
    if (!is_important && important->contains(prop)) {
      continue;
    }
    (*decls)[prop] = value;
    if (is_important) {
      important->insert(prop);
    }
  }
}

// Normalizes a selector such as 'text.actor>tspan' so that splitting on spaces
// yields '>' as its own token.
QVector<CssRule> ParseCssRules(const QString& css) {
  QVector<CssRule> rules;
  int i = 0;
  const int n = css.size();
  while (i < n) {
    while (i < n && css[i].isSpace()) {
      ++i;
    }
    if (i >= n) {
      break;
    }

    const int brace = css.indexOf(QChar('{'), i);
    if (brace < 0) {
      break;
    }
    QString selector_block = css.mid(i, brace - i).trimmed();

    int j = brace + 1;
    int depth = 1;
    while (j < n && depth > 0) {
      if (css[j] == QChar('{')) {
        ++depth;
      } else if (css[j] == QChar('}')) {
        --depth;
      }
      ++j;
    }
    if (depth != 0) {
      break;
    }
    const QString body = css.mid(brace + 1, j - brace - 2);
    i = j;

    if (selector_block.startsWith(QChar('@'))) {
      continue;
    }

    selector_block.replace(QRegularExpression(QStringLiteral("\\s*>\\s*")),
                           QStringLiteral(" > "));
    selector_block.replace(QRegularExpression(QStringLiteral(">")),
                           QStringLiteral(" > "));

    const QStringList selectors = selector_block.split(QChar(','));
    for (const QString& sel : selectors) {
      const QString s = sel.trimmed();
      if (s.isEmpty()) {
        continue;
      }

      CssRule rule;
      bool ok = true;
      bool pending_child = false;
      const QStringList parts =
          s.split(QRegularExpression(QStringLiteral("\\s+")));
      for (const QString& part : parts) {
        if (part.isEmpty()) {
          continue;
        }
        if (part == QLatin1String(">")) {
          if (rule.chain.isEmpty()) {
            ok = false;
            break;
          }
          pending_child = true;
          continue;
        }
        SimpleSelector simple;
        if (!ParseSimple(part, &simple)) {
          ok = false;
          break;
        }
        SelectorPart sp;
        sp.sel = simple;
        sp.direct_child = pending_child && !rule.chain.isEmpty();
        pending_child = false;
        rule.chain.append(sp);
        rule.spec_ids += simple.id.isEmpty() ? 0 : 1;
        rule.spec_classes += simple.classes.size();
        rule.spec_tags += simple.tag.isEmpty() ? 0 : 1;
      }
      if (!ok || rule.chain.isEmpty() || pending_child) {
        continue;
      }
      ParseDecls(body, &rule.decls, &rule.important);
      rules.append(rule);
    }
  }
  return rules;
}

bool MatchSimple(const ElementInfo& e, const SimpleSelector& s) {
  if (!s.id.isEmpty() && e.id != s.id) {
    return false;
  }
  if (!s.tag.isEmpty() && e.tag != s.tag) {
    return false;
  }
  for (const QString& c : s.classes) {
    if (!e.classes.contains(c)) {
      return false;
    }
  }
  return true;
}

// Matches the whole chain from right to left; checking only the last part would
// miss rules like "#m0 .node rect".
bool MatchChain(const QVector<ElementInfo>& stack, const CssRule& rule) {
  if (rule.chain.isEmpty() || stack.isEmpty()) {
    return false;
  }
  int si = stack.size() - 1;
  int ci = rule.chain.size() - 1;
  if (!MatchSimple(stack[si], rule.chain[ci].sel)) {
    return false;
  }
  --si;
  --ci;
  while (ci >= 0) {
    if (rule.chain[ci + 1].direct_child) {
      if (si < 0 || !MatchSimple(stack[si], rule.chain[ci].sel)) {
        return false;
      }
      --si;
      --ci;
    } else {
      bool found = false;
      while (si >= 0) {
        if (MatchSimple(stack[si], rule.chain[ci].sel)) {
          found = true;
          --si;
          --ci;
          break;
        }
        --si;
      }
      if (!found) {
        return false;
      }
    }
  }
  return true;
}

QString BuildStyle(const QHash<QString, QString>& decls,
                   const QSet<QString>& important) {
  QString out;
  for (auto it = decls.constBegin(); it != decls.constEnd(); ++it) {
    if (!out.isEmpty()) {
      out += QChar(';');
    }
    out += it.key();
    out += QChar(':');
    out += it.value();
    if (important.contains(it.key())) {
      out += QStringLiteral(" !important");
    }
  }
  return out;
}

}  // namespace

QString InlineSvgCss(const QString& svg, const QString& font_family) {
  static const QRegularExpression kStyle(
      QStringLiteral("<style[^>]*>(.*?)</style>"),
      QRegularExpression::DotMatchesEverythingOption);

  QString css;
  QString svg_without_style;
  svg_without_style.reserve(svg.size());
  int pos = 0;
  auto it = kStyle.globalMatch(svg);
  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    css += match.captured(1) + QChar('\n');
    svg_without_style.append(svg.constData() + pos,
                             match.capturedStart() - pos);
    pos = match.capturedEnd();
  }
  svg_without_style.append(svg.constData() + pos, svg.size() - pos);

  // Decode entities before parsing: the ';' in font-family:&quot;trebuchet
  // ms&quot; belongs to the entity. Splitting there cuts the value at &quot,
  // which corrupts the attribute and makes the whole SVG fail to parse.
  css = UnescapeHtml(css);

  const QVector<CssRule> parsed = ParseCssRules(css);
  if (parsed.isEmpty()) {
    return svg_without_style;
  }
  // Specificity decides, then document order. After sorting once, the order of
  // the loop below is the priority.
  QVector<CssRule> rules = parsed;
  std::stable_sort(rules.begin(), rules.end(),
                   [](const CssRule& a, const CssRule& b) {
                     if (a.spec_ids != b.spec_ids) {
                       return a.spec_ids < b.spec_ids;
                     }
                     if (a.spec_classes != b.spec_classes) {
                       return a.spec_classes < b.spec_classes;
                     }
                     return a.spec_tags < b.spec_tags;
                   });

  // Index rules by their rightmost selector, so an element checks only a few
  // candidates instead of every rule (large diagrams have hundreds of both).
  // Rules are already in cascade order, so applying the sorted candidate
  // indices gives the same result as walking all of them.
  QHash<QString, QVector<int>> rules_by_id;
  QHash<QString, QVector<int>> rules_by_class;
  QHash<QString, QVector<int>> rules_by_tag;
  QVector<int> rules_unindexed;
  for (int r = 0; r < rules.size(); ++r) {
    const SimpleSelector& last = rules.at(r).chain.last().sel;
    if (!last.id.isEmpty()) {
      rules_by_id[last.id].append(r);
    } else if (!last.classes.isEmpty()) {
      // The first class is enough for the index: a matching element has all the
      // classes, so it has the first.
      rules_by_class[last.classes.first()].append(r);
    } else if (!last.tag.isEmpty()) {
      rules_by_tag[last.tag].append(r);
    } else {
      rules_unindexed.append(r);
    }
  }

  static const QRegularExpression kTag(
      QStringLiteral("<(/)?([a-zA-Z][a-zA-Z0-9:_-]*)((?:\\s[^>]*?)?)(/)?>"),
      QRegularExpression::DotMatchesEverythingOption);
  static const QRegularExpression kAttr(
      QStringLiteral("([a-zA-Z][a-zA-Z0-9:_-]*)\\s*=\\s*\"([^\"]*)\""));

  // These properties are also written as attributes, because QSvgRenderer reads
  // attributes, not style.
  static const char* const kPresAttrs[] = {"fill",
                                           "stroke",
                                           "stroke-width",
                                           "stroke-dasharray",
                                           "stroke-linecap",
                                           "stroke-linejoin",
                                           "fill-rule",
                                           "fill-opacity",
                                           "stroke-opacity",
                                           "opacity",
                                           "font-size",
                                           "font-family",
                                           "font-weight",
                                           "font-style",
                                           "text-anchor",
                                           "dominant-baseline",
                                           "alignment-baseline",
                                           nullptr};

  QString out;
  out.reserve(svg_without_style.size() + 4096);
  QVector<ElementInfo> stack;
  pos = 0;

  it = kTag.globalMatch(svg_without_style);
  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    out.append(svg_without_style.constData() + pos,
               match.capturedStart() - pos);
    pos = match.capturedEnd();

    const bool is_close = !match.captured(1).isEmpty();
    const QString tag_name = match.captured(2);
    const QString attrs_str = match.captured(3);
    const bool self_close = !match.captured(4).isEmpty();

    if (is_close) {
      if (!stack.isEmpty()) {
        stack.removeLast();
      }
      // Append the range directly, without the temporary QString of
      // captured(0).
      out.append(svg_without_style.constData() + match.capturedStart(),
                 match.capturedLength());
      continue;
    }

    QHash<QString, QString> attrs;
    QStringList attr_order;
    auto attr_it = kAttr.globalMatch(attrs_str);
    while (attr_it.hasNext()) {
      const QRegularExpressionMatch am = attr_it.next();
      const QString name = am.captured(1);
      if (!attrs.contains(name)) {
        attr_order.append(name);
      }
      attrs[name] = am.captured(2);
    }

    ElementInfo current;
    current.tag = tag_name;
    current.id = attrs.value(QStringLiteral("id"));
    current.classes = attrs.value(QStringLiteral("class"))
                          .split(QRegularExpression(QStringLiteral("\\s+")));
    current.classes.removeAll(QString());
    stack.append(current);

    QHash<QString, QString> decls;
    QSet<QString> important;
    ParseDecls(UnescapeHtml(attrs.value(QStringLiteral("style"))), &decls,
               &important);
    // Inline style beats every normal rule, and inline !important beats
    // external !important: a style attribute has specificity (1,0,0,0), the
    // highest in the author origin. Record both key sets from the initial
    // parse, since the rules overwrite decls below and its origin would be
    // lost. An explicit loop instead of the iterator constructor behaves the
    // same on every supported Qt version.
    QSet<QString> inline_keys;
    QSet<QString> inline_important;
    for (auto dit = decls.constBegin(); dit != decls.constEnd(); ++dit) {
      inline_keys.insert(dit.key());
      if (important.contains(dit.key())) {
        inline_important.insert(dit.key());
      }
    }

    QVector<int> candidates = rules_unindexed;
    auto add_bucket = [&candidates](const QVector<int>& bucket) {
      candidates += bucket;
    };
    if (!current.id.isEmpty()) {
      const auto it_id = rules_by_id.constFind(current.id);
      if (it_id != rules_by_id.constEnd()) {
        add_bucket(*it_id);
      }
    }
    for (const QString& cls : current.classes) {
      const auto it_class = rules_by_class.constFind(cls);
      if (it_class != rules_by_class.constEnd()) {
        add_bucket(*it_class);
      }
    }
    const auto it_tag = rules_by_tag.constFind(current.tag);
    if (it_tag != rules_by_tag.constEnd()) {
      add_bucket(*it_tag);
    }
    std::sort(candidates.begin(), candidates.end());

    for (int rule_index : candidates) {
      const CssRule& rule = rules.at(rule_index);
      if (!MatchChain(stack, rule)) {
        continue;
      }
      for (auto dit = rule.decls.constBegin(); dit != rule.decls.constEnd();
           ++dit) {
        if (inline_important.contains(dit.key())) {
          continue;
        }
        const bool new_important = rule.important.contains(dit.key());
        const bool old_important = important.contains(dit.key());
        if (old_important && !new_important) {
          continue;
        }
        if (inline_keys.contains(dit.key()) && !new_important) {
          continue;
        }
        decls[dit.key()] = dit.value();
        if (new_important) {
          important.insert(dit.key());
        }
      }
    }

    // Force the font family after all rules, so it depends neither on whether
    // Qt inherits font-family nor on the cascade above.
    if (!font_family.isEmpty()) {
      decls[QStringLiteral("font-family")] = font_family;
      important.remove(QStringLiteral("font-family"));
    }

    out += QChar('<') + tag_name;
    QSet<QString> written;
    for (const QString& name : attr_order) {
      if (name == QLatin1String("style")) {
        continue;
      }
      const QString value = decls.contains(name) ? EscapeHtml(decls.value(name))
                                                 : attrs.value(name);
      out += QChar(' ') + name + QStringLiteral("=\"") + value + QChar('"');
      written.insert(name);
    }
    for (int i = 0; kPresAttrs[i] != nullptr; ++i) {
      const QString key = QString::fromLatin1(kPresAttrs[i]);
      if (decls.contains(key) && !written.contains(key)) {
        out += QChar(' ') + key + QStringLiteral("=\"") +
               EscapeHtml(decls.value(key)) + QChar('"');
        written.insert(key);
      }
    }
    const QString merged = BuildStyle(decls, important);
    if (!merged.isEmpty()) {
      out += QStringLiteral(" style=\"") + EscapeHtml(merged) + QChar('"');
    }
    out += self_close ? QStringLiteral("/>") : QStringLiteral(">");

    if (self_close) {
      stack.removeLast();
    }
  }
  out.append(svg_without_style.constData() + pos,
             svg_without_style.size() - pos);
  return out;
}
