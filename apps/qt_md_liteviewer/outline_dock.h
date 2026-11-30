#ifndef FILE_APPS_QT_MD_LITEVIEWER_OUTLINE_DOCK_H_
#define FILE_APPS_QT_MD_LITEVIEWER_OUTLINE_DOCK_H_

#include <QDockWidget>

class MarkdownView;
class QTreeWidget;
class QTreeWidgetItem;

// Heading tree of the current document. Rebuilt whenever the view's outline
// changes; activating a heading scrolls the document to it.
class OutlineDock : public QDockWidget {
  Q_OBJECT

 public:
  explicit OutlineDock(MarkdownView* view, QWidget* parent = nullptr);
  ~OutlineDock() override;

  QTreeWidget* tree() const { return tree_; }

 private:
  void initUi();
  void initSignals();
  void Rebuild();
  void OnItemActivated(QTreeWidgetItem* item);

  MarkdownView* view_ = nullptr;
  QTreeWidget* tree_ = nullptr;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_OUTLINE_DOCK_H_
