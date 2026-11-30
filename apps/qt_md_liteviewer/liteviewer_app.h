#ifndef FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_APP_H_
#define FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_APP_H_

#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>

#include "markdown_types.h"
#include "recent_files.h"
#include "theme_follower.h"

class LiteViewerWindow;
struct HandoffMessage;

// Owns every top-level window of the process and the state they share. All
// windows share one process, so the render service, JS runtimes and caches
// are created only once.
class LiteViewerApp : public QObject {
  Q_OBJECT

 public:
  // Loads the recent-files list (dropping missing files) and the theme mode
  // from QSettings.
  explicit LiteViewerApp(QObject* parent = nullptr);
  ~LiteViewerApp() override;

  // Creates and shows an empty window, cascaded from the active one.
  LiteViewerWindow* NewWindow();
  // Opens one window per path; with no paths, opens one welcome window.
  // Returns the windows it created, in the order of |paths|.
  QList<LiteViewerWindow*> OpenPaths(const QStringList& paths);
  // Opens the files of another launch and brings the last new window to
  // the front.
  QList<LiteViewerWindow*> OpenHandoff(const HandoffMessage& message);

  // Live windows, oldest first. Closed windows drop out automatically.
  QList<LiteViewerWindow*> windows() const;
  const RecentFiles& recent_files() const { return recent_files_; }

  // Applies |mode| to every window, now and later. |remember| saves it for
  // the next start; --theme passes false so it lasts for one run only.
  void SetThemeMode(ThemeMode mode, bool remember = true);
  ThemeMode theme_mode() const { return theme_mode_; }
  // What the windows show now: |theme_mode| resolved against the desktop.
  MarkdownTheme current_theme() const;

 private:
  // |cascade_from| null means the active window, else the newest one.
  LiteViewerWindow* CreateWindow(LiteViewerWindow* cascade_from);
  LiteViewerWindow* ActiveOrNewestWindow() const;
  static void Activate(LiteViewerWindow* window,
                       const QString& activation_token);
  void LoadRecentFiles();
  void SaveRecentFiles() const;
  void LoadThemeMode();
  void ApplyTheme();

  QList<QPointer<LiteViewerWindow>> windows_;
  RecentFiles recent_files_;
  ThemeFollower* theme_follower_ = nullptr;
  ThemeMode theme_mode_ = ThemeMode::kAuto;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_APP_H_
