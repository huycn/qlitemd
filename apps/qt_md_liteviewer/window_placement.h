#ifndef FILE_APPS_QT_MD_LITEVIEWER_WINDOW_PLACEMENT_H_
#define FILE_APPS_QT_MD_LITEVIEWER_WINDOW_PLACEMENT_H_

#include <QPoint>
#include <QRect>
#include <QSize>

constexpr int kCascadeStep = 32;

// Top-left for a new window of |size| cascaded from a window whose frame is
// |previous|. Starts over at the top-left of |available| (the screen's
// usable area) when the cascaded window would leave it.
QPoint CascadePosition(const QRect& previous, const QSize& size,
                       const QRect& available, int step = kCascadeStep);

#endif  // FILE_APPS_QT_MD_LITEVIEWER_WINDOW_PLACEMENT_H_
