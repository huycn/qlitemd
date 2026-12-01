#include "liteviewer_app.h"

#include <memory>

#include <QApplication>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QWidget>

#include "document_files.h"
#include "handoff_message.h"
#include "liteviewer_window.h"
#include "markdown_view.h"
#include "window_placement.h"

namespace {

// Moves and resizes arrive in bursts; write the layout once they settle.
constexpr int kLayoutSaveDelayMs = 500;

}  // namespace

LiteViewerApp::LiteViewerApp(QObject* parent)
    : QObject(parent),
      layout_timer_(new QTimer(this)),
      theme_follower_(new ThemeFollower(this)) {
  LoadRecentFiles();
  theme_mode_ = settings_.theme_mode();
  if (theme_mode_ != ThemeMode::kAuto) {
    ThemeFollower::RequestAppColorScheme(theme_mode_);
  }
  view_options_ = settings_.view_options();
  layout_timer_->setSingleShot(true);
  layout_timer_->setInterval(kLayoutSaveDelayMs);
  connect(layout_timer_, &QTimer::timeout, this,
          [this] { SaveLayoutOf(layout_source_.data()); });
  connect(theme_follower_, &ThemeFollower::systemDarkChanged, this, [this] {
    if (theme_mode_ == ThemeMode::kAuto) {
      ApplyTheme();
    }
  });
}

LiteViewerApp::~LiteViewerApp() {
  SaveNow();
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
  ConnectWindow(window);

  // Before any content loads, so the first render already uses them.
  window->SetThemeMode(theme_mode_);
  window->SetTheme(current_theme());
  window->SetViewOptions(view_options_);
  window->SetReopenLastFile(settings_.reopen_last_file());
  window->view()->SetZoomFactor(settings_.zoom());
  // Size and dock layout of the window the user arranged last.
  const QByteArray geometry = settings_.window_geometry();
  if (!geometry.isEmpty()) {
    window->restoreGeometry(geometry);
  }
  const QByteArray state = settings_.window_state();
  if (!state.isEmpty()) {
    window->restoreState(state);
  }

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

QList<LiteViewerWindow*> LiteViewerApp::OpenStartup(const QStringList& paths) {
  if (!paths.isEmpty()) {
    return OpenPaths(paths);
  }
  const LastDocument last = settings_.last_document();
  if (settings_.reopen_last_file() && !last.path.isEmpty() &&
      CheckReadable(last.path, nullptr)) {
    LiteViewerWindow* window = NewWindow();
    window->OpenFileAt(last.path, last.scroll);
    return {window};
  }
  return OpenPaths({});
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
    settings_.set_theme_mode(mode);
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

void LiteViewerApp::SetViewOptions(const ViewOptions& options) {
  view_options_ = options;
  settings_.set_view_options(options);
  for (LiteViewerWindow* window : windows()) {
    window->SetViewOptions(options);
  }
}

void LiteViewerApp::SetReopenLastFile(bool enabled) {
  settings_.set_reopen_last_file(enabled);
  for (LiteViewerWindow* window : windows()) {
    window->SetReopenLastFile(enabled);
  }
}

void LiteViewerApp::SaveNow() {
  if (layout_timer_->isActive()) {
    layout_timer_->stop();
    SaveLayoutOf(layout_source_.data());
  }
  settings_.Sync();
}

void LiteViewerApp::ConnectWindow(LiteViewerWindow* window) {
  connect(window, &LiteViewerWindow::documentOpened, this,
          [this](const QString& path) {
            recent_files_.Add(path);
            SaveRecentFiles();
            // Saved now so a crash or a killed session still reopens it;
            // closing the window adds the scroll position.
            LastDocument document;
            document.path = path;
            settings_.set_last_document(document);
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
  connect(window, &LiteViewerWindow::viewOptionsRequested, this,
          &LiteViewerApp::SetViewOptions);
  connect(window, &LiteViewerWindow::reopenLastFileToggled, this,
          &LiteViewerApp::SetReopenLastFile);
  connect(window, &LiteViewerWindow::newWindowRequested, this, [this] {
    LiteViewerWindow* created = NewWindow();
    created->ShowWelcome();
    Activate(created, QString());
  });
  // The last zoom chosen anywhere becomes the zoom of new windows.
  connect(window->view(), &MarkdownView::zoomChanged, this,
          [this](qreal zoom) { settings_.set_zoom(zoom); });
  connect(window, &LiteViewerWindow::layoutChanged, this, [this, window] {
    layout_source_ = window;
    layout_timer_->start();
  });
  connect(window, &LiteViewerWindow::activated, this,
          [this, window] { last_active_ = window; });
  connect(window, &LiteViewerWindow::closing, this,
          [this, window] { OnWindowClosing(window); });
}

void LiteViewerApp::OnWindowClosing(LiteViewerWindow* window) {
  if (layout_timer_->isActive() && layout_source_ == window) {
    layout_timer_->stop();
    SaveLayoutOf(window);
  }
  // The active window's document is the one to reopen. Without activation
  // (offscreen, or a window that never got focus) the last window to close
  // decides. A window without a document leaves the previous choice.
  const QList<LiteViewerWindow*> live = windows();
  const bool decides = window == last_active_.data() || last_active_.isNull() ||
                       (live.size() == 1 && live.first() == window);
  const QString file = window->view()->current_file();
  if (decides && !file.isEmpty()) {
    LastDocument document;
    document.path = file;
    document.scroll = window->view()->ScrollPosition();
    settings_.set_last_document(document);
  }
}

void LiteViewerApp::SaveLayoutOf(LiteViewerWindow* window) {
  if (window == nullptr) {
    return;
  }
  settings_.set_window_layout(window->saveGeometry(), window->saveState());
}

void LiteViewerApp::LoadRecentFiles() {
  recent_files_.SetEntries(settings_.recent_files());
  if (recent_files_.DropMissing()) {
    SaveRecentFiles();
  }
}

void LiteViewerApp::SaveRecentFiles() {
  settings_.set_recent_files(recent_files_.entries());
}
