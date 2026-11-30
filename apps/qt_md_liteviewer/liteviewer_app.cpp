#include "liteviewer_app.h"

#include <memory>

#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QWidget>

#include "handoff_message.h"
#include "liteviewer_window.h"
#include "window_placement.h"

namespace {

constexpr char kRecentFilesKey[] = "recent_files";
constexpr char kThemeModeKey[] = "theme_mode";

}  // namespace

LiteViewerApp::LiteViewerApp(QObject* parent)
    : QObject(parent), theme_follower_(new ThemeFollower(this)) {
  LoadRecentFiles();
  LoadThemeMode();
  connect(theme_follower_, &ThemeFollower::systemDarkChanged, this, [this] {
    if (theme_mode_ == ThemeMode::kAuto) {
      ApplyTheme();
    }
  });
}

LiteViewerApp::~LiteViewerApp() {
  // Windows still open here (e.g. after app.exit() in --smoke mode) must die
  // while QApplication is alive, so take ownership back and destroy them.
  for (const QPointer<LiteViewerWindow>& window : windows_) {
    std::unique_ptr<LiteViewerWindow> owned(window.data());
  }
  // A forced scheme is process-wide; do not leave it behind.
  if (theme_mode_ != ThemeMode::kAuto) {
    ThemeFollower::RequestAppColorScheme(ThemeMode::kAuto);
  }
}

LiteViewerWindow* LiteViewerApp::NewWindow() { return CreateWindow(nullptr); }

LiteViewerWindow* LiteViewerApp::CreateWindow(LiteViewerWindow* cascade_from) {
  LiteViewerWindow* previous =
      cascade_from != nullptr ? cascade_from : ActiveOrNewestWindow();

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
  connect(window, &LiteViewerWindow::themeModeRequested, this,
          [this](ThemeMode mode) { SetThemeMode(mode); });
  // Before any content loads, so the first render already has the theme.
  window->SetThemeMode(theme_mode_);
  window->SetTheme(current_theme());
  connect(window, &LiteViewerWindow::newWindowRequested, this, [this] {
    LiteViewerWindow* created = NewWindow();
    created->ShowWelcome();
    Activate(created, QString());
  });

  // Compositors that place windows themselves (Wayland) ignore this.
  if (previous != nullptr) {
    // screenAt() rather than QWidget::screen(), which needs Qt 5.14.
    const QScreen* screen =
        QGuiApplication::screenAt(previous->frameGeometry().center());
    const QRect available =
        screen != nullptr ? screen->availableGeometry() : QRect();
    window->move(
        CascadePosition(previous->frameGeometry(), window->size(), available));
  }
  window->show();
  return window;
}

LiteViewerWindow* LiteViewerApp::ActiveOrNewestWindow() const {
  const QList<LiteViewerWindow*> live = windows();
  QWidget* active = QApplication::activeWindow();
  for (LiteViewerWindow* window : live) {
    if (window == active) {
      return window;
    }
  }
  return live.isEmpty() ? nullptr : live.last();
}

QList<LiteViewerWindow*> LiteViewerApp::OpenPaths(const QStringList& paths) {
  QList<LiteViewerWindow*> opened;
  if (paths.isEmpty()) {
    LiteViewerWindow* window = NewWindow();
    window->ShowWelcome();
    opened.append(window);
    return opened;
  }
  // Cascade each window from the one before it; activation is asynchronous,
  // so the active window would not move on between them.
  LiteViewerWindow* previous = nullptr;
  for (const QString& path : paths) {
    LiteViewerWindow* window = CreateWindow(previous);
    window->OpenFile(path);
    opened.append(window);
    previous = window;
  }
  return opened;
}

QList<LiteViewerWindow*> LiteViewerApp::OpenHandoff(
    const HandoffMessage& message) {
  const QList<LiteViewerWindow*> opened =
      OpenPaths(ResolveHandoffPaths(message));
  if (!opened.isEmpty()) {
    Activate(opened.last(), message.activation_token);
  }
  return opened;
}

void LiteViewerApp::Activate(LiteViewerWindow* window,
                             const QString& activation_token) {
  window->raise();
  // Wayland only lets a window take focus with a token from the launcher.
  // Qt's xdg-activation support reads it from this variable when the window
  // asks to be activated; without one the window may open behind others.
  if (!activation_token.isEmpty() &&
      QGuiApplication::platformName().startsWith(QLatin1String("wayland"))) {
    qputenv("XDG_ACTIVATION_TOKEN", activation_token.toUtf8());
  }
  window->activateWindow();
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

void LiteViewerApp::SetThemeMode(ThemeMode mode, bool remember) {
  if (remember) {
    QSettings().setValue(QLatin1String(kThemeModeKey), ThemeModeName(mode));
  }
  if (mode == theme_mode_) {
    return;
  }
  theme_mode_ = mode;
  ThemeFollower::RequestAppColorScheme(mode);
  ApplyTheme();
}

MarkdownTheme LiteViewerApp::current_theme() const {
  return ResolveTheme(theme_mode_, theme_follower_->system_dark());
}

void LiteViewerApp::ApplyTheme() {
  const MarkdownTheme theme = current_theme();
  for (LiteViewerWindow* window : windows()) {
    window->SetThemeMode(theme_mode_);
    window->SetTheme(theme);
  }
}

void LiteViewerApp::LoadThemeMode() {
  ThemeMode mode = ThemeMode::kAuto;
  // An unknown value (hand-edited, or from a newer version) means Auto.
  ParseThemeMode(QSettings().value(QLatin1String(kThemeModeKey)).toString(),
                 &mode);
  theme_mode_ = mode;
  if (mode != ThemeMode::kAuto) {
    ThemeFollower::RequestAppColorScheme(mode);
  }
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
