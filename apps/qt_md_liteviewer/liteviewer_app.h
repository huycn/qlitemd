#ifndef FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_APP_H_
#define FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_APP_H_

#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QtGlobal>

#include "liteviewer_settings.h"
#include "markdown_types.h"
#include "recent_files.h"
#include "theme_follower.h"

class LiteViewerWindow;
class QTimer;
struct HandoffMessage;

// Owns every top-level window of the process and the state they share. All
// windows share one process, so the render service, JS runtimes and caches
// are created only once.
class LiteViewerApp : public QObject {
  Q_OBJECT

 public:
  // Loads every setting; recent files that no longer exist are dropped.
  explicit LiteViewerApp(QObject* parent = nullptr);
  ~LiteViewerApp() override;

  // Creates and shows an empty window, cascaded from the active one.
  LiteViewerWindow* NewWindow();
  // Opens one window per path; with no paths, opens one welcome window.
  // Returns the windows it created, in the order of |paths|.
  QList<LiteViewerWindow*> OpenPaths(const QStringList& paths);
  // Startup of the main instance: |paths| when given; otherwise the last
  // document at its last scroll position (if enabled and still readable);
  // otherwise one welcome window.
  QList<LiteViewerWindow*> OpenStartup(const QStringList& paths);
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

  // View menu switches: every window, now and later; saved.
  void SetViewOptions(const ViewOptions& options);
  const ViewOptions& view_options() const { return view_options_; }
  void SetReopenLastFile(bool enabled);

  LiteViewerSettings& settings() { return settings_; }
  // Writes the pending window layout and settings now (also on exit).
  void SaveNow();

 private:
  // |cascade_from| null means the active window, else the newest one.
  LiteViewerWindow* CreateWindow(LiteViewerWindow* cascade_from);
  LiteViewerWindow* ActiveOrNewestWindow() const;
  static void Activate(LiteViewerWindow* window,
                       const QString& activation_token);
  void LoadRecentFiles();
  void SaveRecentFiles();
  void ApplyTheme();
  void ConnectWindow(LiteViewerWindow* window);
  void OnWindowClosing(LiteViewerWindow* window);
  void SaveLayoutOf(LiteViewerWindow* window);

  QList<QPointer<LiteViewerWindow>> windows_;
  LiteViewerSettings settings_;
  RecentFiles recent_files_;
  ViewOptions view_options_;
  // Most recently active window; its document is the one to reopen.
  QPointer<LiteViewerWindow> last_active_;
  // Window whose layout changed; saved once moves and resizes settle.
  QPointer<LiteViewerWindow> layout_source_;
  QTimer* layout_timer_ = nullptr;
  ThemeFollower* theme_follower_ = nullptr;
  ThemeMode theme_mode_ = ThemeMode::kAuto;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_APP_H_
