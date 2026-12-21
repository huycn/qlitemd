#include "svg_rasterizer.h"

#include <QByteArray>
#include <QGuiApplication>
#include <QImage>
#include <QSizeF>
#include <QString>

#include <gtest/gtest.h>

// QtSvg paints through QPainter, which needs a GUI application.
int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", QByteArray("offscreen"));
  QGuiApplication app(argc, argv);
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

namespace {

// Formula SVGs size themselves in pt/ex, so resvg's intrinsic size differs
// from the viewBox. Scaling must use the intrinsic size, or the right side is
// cut off; the rectangle at the right edge catches that.
TEST(SvgRasterizerTest, PtUnitsFillTargetWithoutClipping) {
  const QByteArray svg =
      "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 100 20\" "
      "width=\"100pt\" height=\"20pt\">"
      "<rect x=\"90\" y=\"0\" width=\"10\" height=\"20\" "
      "fill=\"#000000\"/></svg>";
  QImage image;
  QString error;
  ASSERT_TRUE(
      RasterizeSvg(svg, QSizeF(100, 20), 2.0, QString(), &image, &error))
      << error.toStdString();
  ASSERT_EQ(image.size(), QSize(200, 40));

  bool right_ink = false;
  for (int y = 0; y < image.height() && !right_ink; ++y) {
    for (int x = 180; x < image.width(); ++x) {
      if (image.pixelColor(x, y).alpha() > 0) {
        right_ink = true;
        break;
      }
    }
  }
  EXPECT_TRUE(right_ink) << "the right side of a pt-sized SVG was clipped";
}

}  // namespace
