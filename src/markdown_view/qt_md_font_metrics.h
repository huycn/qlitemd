#ifndef FILE_MD_VIEWER_QT_MD_FONT_METRICS_H_
#define FILE_MD_VIEWER_QT_MD_FONT_METRICS_H_

#include <QFontDatabase>
#include <QString>

#include "md_font_metrics.h"

// First installed CJK-capable family, or empty when there is none. Needs
// QGuiApplication; without one the result is empty too.
QString PickCjkFamily();

// Qt-backed metrics for the mdhtml core. A CJK-capable family is picked on the
// GUI thread; QFontMetricsF runs on whichever worker calls Measure.
class QtMdFontMetrics final : public MdFontMetrics {
 public:
  // Must be constructed after QGuiApplication exists (GUI thread).
  QtMdFontMetrics();

  std::string ResolveFamily(std::string_view css_list) const override;
  MdTextMetrics Measure(std::string_view text,
                        const MdFontSpec& font) const override;
  std::string Fingerprint() const override;

  // Family used when rasterizing SVG (empty = leave the SVG's own family).
  QString family() const { return cjk_family_; }

 private:
  QString cjk_family_;
  QFontDatabase database_;
  QString fingerprint_;
};

#endif  // FILE_MD_VIEWER_QT_MD_FONT_METRICS_H_
