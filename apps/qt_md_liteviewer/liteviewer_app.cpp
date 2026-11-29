#include "liteviewer_app.h"

#include <memory>

#include <QSettings>

#include "liteviewer_window.h"

namespace {

constexpr char kRecentFilesKey[] = "recent_files";

}  // namespace

LiteViewerApp::LiteViewerApp(QObject* parent) : QObject(parent) {
  LoadRecentFiles();
}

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
  auto* window = new LiteViewerWindow(&recent_files_);
  windows_.append(window);

  connect(window, &LiteViewerWindow::documentOpened, this,
          [this](const QString& path) {
            recent_files_.Add(path);
            SaveRecentFiles();
          });
  connect(window, &LiteViewerWindow::recentFileUnavailable, this,
          [this](const QString& path) {
            recent_files_.Remove(path);
            SaveRecentFiles();
          });
  connect(window, &LiteViewerWindow::clearRecentRequested, this, [this] {
    recent_files_.Clear();
    SaveRecentFiles();
  });
  connect(window, &LiteViewerWindow::openPathsRequested, this,
          &LiteViewerApp::OpenPaths);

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

void LiteViewerApp::LoadRecentFiles() {
  QSettings settings;
  recent_files_.SetEntries(
      settings.value(QLatin1String(kRecentFilesKey)).toStringList());
  if (recent_files_.DropMissing()) {
    SaveRecentFiles();
  }
}

void LiteViewerApp::SaveRecentFiles() const {
  QSettings settings;
  settings.setValue(QLatin1String(kRecentFilesKey), recent_files_.entries());
}
