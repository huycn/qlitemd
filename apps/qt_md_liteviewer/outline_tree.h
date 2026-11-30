#ifndef FILE_APPS_QT_MD_LITEVIEWER_OUTLINE_TREE_H_
#define FILE_APPS_QT_MD_LITEVIEWER_OUTLINE_TREE_H_

#include <QVector>

// Parent of each heading in a tree built from heading levels (1-6), in
// document order: the nearest earlier heading with a smaller level, or -1
// for a root. Skipped levels (an h3 right under an h1) nest under the
// nearest shallower heading; a document starting at h2 gets h2 roots.
QVector<int> OutlineParents(const QVector<int>& levels);

#endif  // FILE_APPS_QT_MD_LITEVIEWER_OUTLINE_TREE_H_
