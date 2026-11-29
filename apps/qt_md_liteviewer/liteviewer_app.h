#ifndef FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_APP_H_
#define FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_APP_H_

#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>

class LiteViewerWindow;

// Owns every top-level window of the process. All windows share one process,
// so the render service, JS runtimes and caches are created only once.
class LiteViewerApp : public QObject {
  Q_OBJECT

 public:
  explicit LiteViewerApp(QObject* parent = nullptr);
  ~LiteViewerApp() override;

  // Creates and shows an empty window.
  LiteViewerWindow* NewWindow();
  // Opens one window per path; with no paths, opens one welcome window.
  // Returns the windows it created, in the order of |paths|.
  QList<LiteViewerWindow*> OpenPaths(const QStringList& paths);

  // Live windows, oldest first. Closed windows drop out automatically.
  QList<LiteViewerWindow*> windows() const;

 private:
  QList<QPointer<LiteViewerWindow>> windows_;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_LITEVIEWER_APP_H_
