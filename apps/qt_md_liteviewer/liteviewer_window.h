#ifndef FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_WINDOW_H_
#define FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_WINDOW_H_

#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QUrl>

class MarkdownView;
class QAction;
class QDragEnterEvent;
class QDropEvent;
class QMenu;
class QMimeData;
class RecentFiles;

// One top-level window showing one document. Windows are owned by
// LiteViewerApp and delete themselves on close. Anything shared between
// windows (recent files, opening more windows) goes through signals.
class LiteViewerWindow : public QMainWindow {
  Q_OBJECT

 public:
  // |recent_files| is owned by the app and outlives the window; null means
  // the Recent Files menu stays empty.
  explicit LiteViewerWindow(const RecentFiles* recent_files = nullptr,
                            QWidget* parent = nullptr);
  ~LiteViewerWindow() override;

  // Replaces this window's document with |path|, then scrolls to |anchor|
  // when it is non-empty. Returns false when the file cannot be read; the
  // current document then stays on screen and the status bar says why.
  bool OpenFile(const QString& path, const QString& anchor = QString());
  void ShowWelcome();
  // Re-reads the current file and keeps the scroll position.
  void Reload();
  // Handles a link clicked in the document. Public so tests can drive it
  // without synthesizing mouse clicks on rendered HTML.
  void OpenLink(const QUrl& url);

  MarkdownView* view() const { return view_; }

  // Markdown files among dropped URLs, in drop order.
  static QStringList DroppedMarkdownFiles(const QMimeData* mime);

 signals:
  // A different file was committed to the view (not emitted for reloads).
  void documentOpened(const QString& path);
  // Extra files (from a multi-select or drop) that need windows of their own.
  void openPathsRequested(const QStringList& paths);
  void clearRecentRequested();
  void recentFileUnavailable(const QString& path);

 protected:
  void dragEnterEvent(QDragEnterEvent* event) override;
  void dropEvent(QDropEvent* event) override;

 private:
  void initUi();
  void initMenus();
  void initSignals();

  void ShowOpenDialog();
  // First path replaces this window's document; the rest go to new windows.
  void OpenPathsHere(const QStringList& paths);
  void RebuildRecentMenu();
  void OnRenderFinished();
  void OnLoadFailed(const QString& path);
  void ShowStatus(const QString& message);
  void UpdateTitle();
  void UpdateActions();

  const RecentFiles* recent_files_ = nullptr;
  MarkdownView* view_ = nullptr;
  QMenu* recent_menu_ = nullptr;
  QAction* reload_action_ = nullptr;
  // Last file announced through documentOpened().
  QString reported_file_;
  // Applied once after the next committed render.
  QString pending_anchor_;
  int pending_scroll_ = -1;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_WINDOW_H_
