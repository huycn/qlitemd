#ifndef FILE_APPS_QT_MD_LITEVIEWER_FIND_BAR_H_
#define FILE_APPS_QT_MD_LITEVIEWER_FIND_BAR_H_

#include <QString>
#include <QWidget>

class MarkdownView;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;

// Status line for one search: "3 of 12", a note when the search wrapped
// around, or "No results". |index| is 0-based.
QString FindStatusText(bool found, int index, int count, bool wrapped,
                       bool backward);

// Find-in-page bar shown under the document. Searches as you type; Enter
// and F3 go to the next match, Shift+Enter and Shift+F3 to the previous one,
// Esc closes the bar.
class FindBar : public QWidget {
  Q_OBJECT

 public:
  explicit FindBar(MarkdownView* view, QWidget* parent = nullptr);
  ~FindBar() override;

  // Shows the bar and focuses the search field with its text selected.
  void Open();
  // Hides the bar and hands focus back to the document. The selection stays
  // so the match can still be copied.
  void Close();
  // Open the bar first when there is nothing to search for yet.
  void FindNext();
  void FindPrevious();
  // The document changed: old match numbers no longer apply.
  void ResetStatus();

  QString status_text() const;

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  void initUi();
  void initSignals();
  void Search(bool incremental, bool backward);

  MarkdownView* view_ = nullptr;
  QLineEdit* edit_ = nullptr;
  QPushButton* previous_button_ = nullptr;
  QPushButton* next_button_ = nullptr;
  QCheckBox* case_box_ = nullptr;
  QLabel* status_label_ = nullptr;
  QPushButton* close_button_ = nullptr;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_FIND_BAR_H_
