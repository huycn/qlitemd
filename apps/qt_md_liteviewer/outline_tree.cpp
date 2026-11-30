#include "outline_tree.h"

QVector<int> OutlineParents(const QVector<int>& levels) {
  QVector<int> parents;
  parents.reserve(levels.size());
  // Indices of the open headings, shallowest first.
  QVector<int> open;
  for (int i = 0; i < levels.size(); ++i) {
    while (!open.isEmpty() && levels[open.last()] >= levels[i]) {
      open.removeLast();
    }
    parents.append(open.isEmpty() ? -1 : open.last());
    open.append(i);
  }
  return parents;
}
