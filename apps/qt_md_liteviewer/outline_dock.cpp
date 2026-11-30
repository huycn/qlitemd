#include "outline_dock.h"

#include <QHeaderView>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVector>

#include "markdown_view.h"
#include "outline_tree.h"

namespace {

constexpr int kAnchorRole = Qt::UserRole;

}  // namespace

OutlineDock::OutlineDock(MarkdownView* view, QWidget* parent)
    : QDockWidget(tr("Outline"), parent), view_(view) {
  initUi();
  initSignals();
  Rebuild();
}

OutlineDock::~OutlineDock() = default;

void OutlineDock::initUi() {
  setObjectName(QStringLiteral("liteviewer_outline_dock"));
  setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable);

  tree_ = new QTreeWidget(this);
  tree_->setObjectName(QStringLiteral("liteviewer_outline_tree"));
  tree_->setHeaderHidden(true);
  tree_->setColumnCount(1);
  tree_->setUniformRowHeights(true);
  tree_->header()->setStretchLastSection(true);
  setWidget(tree_);
}

void OutlineDock::initSignals() {
  connect(view_, &MarkdownView::outlineChanged, this, &OutlineDock::Rebuild);
  // Single click and Enter both jump: the tree is navigation only.
  connect(tree_, &QTreeWidget::itemClicked, this,
          [this](QTreeWidgetItem* item) { OnItemActivated(item); });
  connect(tree_, &QTreeWidget::itemActivated, this,
          [this](QTreeWidgetItem* item) { OnItemActivated(item); });
}

void OutlineDock::Rebuild() {
  tree_->clear();
  const QVector<MarkdownHeading>& headings = view_->outline();
  QVector<int> levels;
  levels.reserve(headings.size());
  for (const MarkdownHeading& heading : headings) {
    levels.append(heading.level);
  }
  const QVector<int> parents = OutlineParents(levels);

  QVector<QTreeWidgetItem*> items;
  items.reserve(headings.size());
  for (int i = 0; i < headings.size(); ++i) {
    QTreeWidgetItem* item = parents[i] < 0
                                ? new QTreeWidgetItem(tree_)
                                : new QTreeWidgetItem(items[parents[i]]);
    item->setText(0, headings[i].text);
    item->setToolTip(0, headings[i].text);
    item->setData(0, kAnchorRole, headings[i].anchor);
    items.append(item);
  }
  tree_->expandAll();
}

void OutlineDock::OnItemActivated(QTreeWidgetItem* item) {
  if (item == nullptr) {
    return;
  }
  const QString anchor = item->data(0, kAnchorRole).toString();
  if (!anchor.isEmpty()) {
    view_->ScrollToAnchor(anchor);
  }
}
