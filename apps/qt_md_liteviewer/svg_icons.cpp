#include "svg_icons.h"

#include <initializer_list>

#include <QFile>
#include <QImage>
#include <QPainter>
#include <QPixmap>
#include <QSvgRenderer>

namespace {

QByteArray ReadResource(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return file.readAll();
}

QPixmap Render(const QByteArray& svg, int size) {
  QSvgRenderer renderer(svg);
  if (!renderer.isValid()) {
    return {};
  }
  QImage image(size, size, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);
  QPainter painter(&image);
  renderer.render(&painter);
  painter.end();
  return QPixmap::fromImage(image);
}

void AddSizes(QIcon* icon, const QByteArray& svg,
              std::initializer_list<int> sizes, QIcon::Mode mode) {
  for (int size : sizes) {
    const QPixmap pixmap = Render(svg, size);
    if (!pixmap.isNull()) {
      icon->addPixmap(pixmap, mode);
    }
  }
}

}  // namespace

QByteArray TintSvg(QByteArray svg, const QColor& color) {
  return svg.replace("currentColor", color.name().toLatin1());
}

QIcon ToolbarIcon(const QString& name, const QColor& color,
                  const QColor& disabled_color) {
  const QByteArray svg = ReadResource(QStringLiteral(":/liteviewer/icons/") +
                                      name + QStringLiteral(".svg"));
  QIcon icon;
  if (svg.isEmpty()) {
    return icon;
  }
  // Up to 48 px covers a 24 px toolbar on 2x screens.
  AddSizes(&icon, TintSvg(svg, color), {16, 24, 32, 48}, QIcon::Normal);
  AddSizes(&icon, TintSvg(svg, disabled_color), {16, 24, 32, 48},
           QIcon::Disabled);
  return icon;
}

QIcon AppIcon() {
  const QByteArray svg =
      ReadResource(QStringLiteral(":/liteviewer/icons/qtmdview.svg"));
  QIcon icon;
  AddSizes(&icon, svg, {16, 24, 32, 48, 64, 128, 256}, QIcon::Normal);
  return icon;
}
