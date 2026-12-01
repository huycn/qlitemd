#ifndef FILE_APPS_QT_MD_LITEVIEWER_SVG_ICONS_H_
#define FILE_APPS_QT_MD_LITEVIEWER_SVG_ICONS_H_

#include <QByteArray>
#include <QColor>
#include <QIcon>
#include <QString>

// Replaces currentColor in |svg| with |color|. The toolbar icons draw with
// currentColor, so one file serves light and dark palettes.
QByteArray TintSvg(QByteArray svg, const QColor& color);

// A toolbar icon from qrc (":/liteviewer/icons/<name>.svg"), drawn in
// |color| and in |disabled_color| for the disabled state. Rendered with
// QSvgRenderer, so it does not depend on the SVG icon-engine plugin.
QIcon ToolbarIcon(const QString& name, const QColor& color,
                  const QColor& disabled_color);

// The application icon at the usual sizes.
QIcon AppIcon();

#endif  // FILE_APPS_QT_MD_LITEVIEWER_SVG_ICONS_H_
