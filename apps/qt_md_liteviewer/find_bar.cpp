#include "find_bar.h"

#include <QCheckBox>
#include <QCoreApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QShortcut>

#include "markdown_view.h"

QString FindStatusText(bool found, int index, int count, bool wrapped,
                       bool backward) {
  if (!found || count <= 0) {
    return QCoreApplication::translate("FindBar", "No results");
  }
  const QString position = QCoreApplication::translate("FindBar", "%1 of %2")
                               .arg(index + 1)
                               .arg(count);
  if (!wrapped) {
    return position;
  }
  return backward ? QCoreApplication::translate("FindBar",
                                                "%1, continued from the bottom")
                        .arg(position)
                  : QCoreApplication::translate("FindBar",
                                                "%1, continued from the top")
                        .arg(position);
}

FindBar::FindBar(MarkdownView* view, QWidget* parent)
    : QWidget(parent), view_(view) {
  initUi();
  initSignals();
}

FindBar::~FindBar() = default;

void FindBar::initUi() {
  setObjectName(QStringLiteral("liteviewer_find_bar"));

  edit_ = new QLineEdit(this);
  edit_->setObjectName(QStringLiteral("liteviewer_find_edit"));
  edit_->setPlaceholderText(tr("Find in document"));
  edit_->setClearButtonEnabled(true);
  edit_->installEventFilter(this);

  previous_button_ = new QPushButton(tr("&Previous"), this);
  previous_button_->setObjectName(QStringLiteral("liteviewer_find_previous"));
  previous_button_->setToolTip(tr("Previous match (Shift+F3)"));
  next_button_ = new QPushButton(tr("&Next"), this);
  next_button_->setObjectName(QStringLiteral("liteviewer_find_next"));
  next_button_->setToolTip(tr("Next match (F3)"));

  case_box_ = new QCheckBox(tr("Match &case"), this);
  case_box_->setObjectName(QStringLiteral("liteviewer_find_case"));

  status_label_ = new QLabel(this);
  status_label_->setObjectName(QStringLiteral("liteviewer_find_status"));

  close_button_ = new QPushButton(tr("Close"), this);
  close_button_->setObjectName(QStringLiteral("liteviewer_find_close"));
  close_button_->setToolTip(tr("Close (Esc)"));

  auto* layout = new QHBoxLayout(this);
  layout->addWidget(edit_, 1);
  layout->addWidget(previous_button_);
  layout->addWidget(next_button_);
  layout->addWidget(case_box_);
  layout->addWidget(status_label_, 1);
  layout->addWidget(close_button_);

  hide();
}

void FindBar::initSignals() {
  connect(edit_, &QLineEdit::textEdited, this,
          [this] { Search(/*incremental=*/true, /*backward=*/false); });
  connect(case_box_, &QCheckBox::toggled, this,
          [this] { Search(/*incremental=*/true, /*backward=*/false); });
  connect(next_button_, &QPushButton::clicked, this, &FindBar::FindNext);
  connect(previous_button_, &QPushButton::clicked, this,
          &FindBar::FindPrevious);
  connect(close_button_, &QPushButton::clicked, this, &FindBar::Close);

  auto* escape = new QShortcut(QKeySequence(Qt::Key_Escape), this);
  escape->setContext(Qt::WidgetWithChildrenShortcut);
  connect(escape, &QShortcut::activated, this, &FindBar::Close);
}

void FindBar::Open() {
  show();
  edit_->setFocus(Qt::ShortcutFocusReason);
  edit_->selectAll();
}

void FindBar::Close() {
  hide();
  view_->setFocus(Qt::OtherFocusReason);
}

void FindBar::FindNext() {
  if (edit_->text().isEmpty()) {
    Open();
    return;
  }
  Search(/*incremental=*/false, /*backward=*/false);
}

void FindBar::FindPrevious() {
  if (edit_->text().isEmpty()) {
    Open();
    return;
  }
  Search(/*incremental=*/false, /*backward=*/true);
}

void FindBar::ResetStatus() { status_label_->clear(); }

QString FindBar::status_text() const { return status_label_->text(); }

bool FindBar::eventFilter(QObject* watched, QEvent* event) {
  // Enter / Shift+Enter in the field step through matches.
  if (watched == edit_ && event->type() == QEvent::KeyPress) {
    const auto* key = static_cast<QKeyEvent*>(event);
    if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
      if (key->modifiers().testFlag(Qt::ShiftModifier)) {
        FindPrevious();
      } else {
        FindNext();
      }
      return true;
    }
  }
  return QWidget::eventFilter(watched, event);
}

void FindBar::Search(bool incremental, bool backward) {
  const QString text = edit_->text();
  if (text.isEmpty()) {
    view_->ClearSelection();
    status_label_->clear();
    return;
  }
  MarkdownView::FindFlags flags = MarkdownView::FindNoFlag;
  if (backward) {
    flags |= MarkdownView::FindBackward;
  }
  if (case_box_->isChecked()) {
    flags |= MarkdownView::FindCaseSensitively;
  }
  bool wrapped = false;
  int index = -1;
  int count = 0;
  const bool found =
      view_->FindText(text, flags, &wrapped, incremental, &index, &count);
  status_label_->setText(
      FindStatusText(found, index, count, wrapped && !incremental, backward));
}
