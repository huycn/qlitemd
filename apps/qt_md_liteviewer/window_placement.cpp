#include "window_placement.h"

QPoint CascadePosition(const QRect& previous, const QSize& size,
                       const QRect& available, int step) {
  const QPoint next = previous.topLeft() + QPoint(step, step);
  const QRect cascaded(next, size);
  if (available.isValid() && !available.contains(cascaded)) {
    return available.topLeft();
  }
  return next;
}
