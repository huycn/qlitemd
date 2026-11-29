#include "liteviewer_app.h"

#include <memory>

#include "liteviewer_window.h"

LiteViewerApp::LiteViewerApp(QObject* parent) : QObject(parent) {}

LiteViewerApp::~LiteViewerApp() {
  // Windows still open here (e.g. after app.exit() in --smoke mode) must die
  // while QApplication is alive, so take ownership back and destroy them.
  for (const QPointer<LiteViewerWindow>& window : windows_) {
    std::unique_ptr<LiteViewerWindow> owned(window.data());
  }
}

LiteViewerWindow* LiteViewerApp::NewWindow() {
  // Top-level and WA_DeleteOnClose: Qt deletes the window when it closes,
  // and QPointer drops the stale entry.
  auto* window = new LiteViewerWindow();
  windows_.append(window);
  window->show();
  return window;
}

QList<LiteViewerWindow*> LiteViewerApp::OpenPaths(const QStringList& paths) {
  QList<LiteViewerWindow*> opened;
  if (paths.isEmpty()) {
    LiteViewerWindow* window = NewWindow();
    window->ShowWelcome();
    opened.append(window);
    return opened;
  }
  for (const QString& path : paths) {
    LiteViewerWindow* window = NewWindow();
    window->OpenFile(path);
    opened.append(window);
  }
  return opened;
}

QList<LiteViewerWindow*> LiteViewerApp::windows() const {
  QList<LiteViewerWindow*> live;
  for (const QPointer<LiteViewerWindow>& window : windows_) {
    if (window) {
      live.append(window.data());
    }
  }
  return live;
}
