#ifndef FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_WINDOW_H_
#define FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_WINDOW_H_

#include <QMainWindow>
#include <QString>
#include <QStringList>
#include <QUrl>

#include "markdown_types.h"
#include "theme_follower.h"

class FindBar;
class MarkdownView;
class OutlineDock;
class QAction;
class QActionGroup;
class QLabel;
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
  // Applies |theme| to the document, or to the placeholder page when there
  // is no document (the view only re-renders documents by itself).
  void SetTheme(MarkdownTheme theme);
  // Checks |mode| in View > Theme without emitting themeModeRequested().
  void SetThemeMode(ThemeMode mode);
  // Re-reads the current file and keeps the scroll position.
  void Reload();
  // Handles a link clicked in the document. Public so tests can drive it
  // without synthesizing mouse clicks on rendered HTML.
  void OpenLink(const QUrl& url);

  MarkdownView* view() const { return view_; }
  FindBar* find_bar() const { return find_bar_; }
  OutlineDock* outline_dock() const { return outline_dock_; }

  // Markdown files among dropped URLs, in drop order.
  static QStringList DroppedMarkdownFiles(const QMimeData* mime);

 signals:
  // A different file was committed to the view (not emitted for reloads).
  void documentOpened(const QString& path);
  // Extra files (from a multi-select or drop) that need windows of their own.
  void openPathsRequested(const QStringList& paths);
  // File > New Window: an empty window in the same process.
  void newWindowRequested();
  // View > Theme: the mode is shared by every window, so the app decides.
  void themeModeRequested(ThemeMode mode);
  void clearRecentRequested();
  void recentFileUnavailable(const QString& path);

 protected:
  void dragEnterEvent(QDragEnterEvent* event) override;
  void dropEvent(QDropEvent* event) override;

 private:
  void initUi();
  void initMenus();
  void initEditMenu();
  void initViewMenu();
  void initSignals();

  void ShowOpenDialog();
  // First path replaces this window's document; the rest go to new windows.
  void OpenPathsHere(const QStringList& paths);
  void RebuildRecentMenu();
  void OnRenderFinished();
  void OnLoadFailed(const QString& path);
  void ShowStatus(const QString& message);
  void ShowPlaceholderText(const QString& text);
  void UpdateTitle();
  void UpdateActions();
  void UpdateZoomLabel();

  const RecentFiles* recent_files_ = nullptr;
  MarkdownView* view_ = nullptr;
  FindBar* find_bar_ = nullptr;
  OutlineDock* outline_dock_ = nullptr;
  QLabel* zoom_label_ = nullptr;
  QMenu* recent_menu_ = nullptr;
  QAction* reload_action_ = nullptr;
  QAction* theme_auto_action_ = nullptr;
  QAction* theme_light_action_ = nullptr;
  QAction* theme_dark_action_ = nullptr;
  // Text of the placeholder on screen; empty once a document is shown.
  QString placeholder_text_;
  // Last file announced through documentOpened().
  QString reported_file_;
  // Applied once after the next committed render.
  QString pending_anchor_;
  int pending_scroll_ = -1;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_WINDOW_H_
