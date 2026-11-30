#include "liteviewer_window.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QStatusBar>
#include <QVBoxLayout>

#include "document_files.h"
#include "find_bar.h"
#include "link_target.h"
#include "markdown_view.h"
#include "outline_dock.h"
#include "recent_files.h"

namespace {

constexpr int kStatusTimeoutMs = 5000;
// Recent entries 1-9 get a keyboard mnemonic.
constexpr int kMaxMnemonic = 9;

// Menu text that shows |keys| next to |text| without registering them as a
// shortcut. MarkdownView already owns the zoom keys as window shortcuts; a
// QAction with the same keys would make Qt treat both as ambiguous and fire
// neither.
QString WithShortcutHint(const QString& text, const char* keys) {
  return text + QLatin1Char('\t') +
         QKeySequence(QLatin1String(keys)).toString(QKeySequence::NativeText);
}

QString EscapeMnemonic(QString text) {
  return text.replace(QLatin1Char('&'), QStringLiteral("&&"));
}

}  // namespace

LiteViewerWindow::LiteViewerWindow(const RecentFiles* recent_files,
                                   QWidget* parent)
    : QMainWindow(parent), recent_files_(recent_files) {
  initUi();
  initMenus();
  initSignals();
}

LiteViewerWindow::~LiteViewerWindow() = default;

void LiteViewerWindow::initUi() {
  setObjectName(QStringLiteral("liteviewer_window"));
  setAttribute(Qt::WA_DeleteOnClose);
  setAcceptDrops(true);
  resize(900, 700);

  auto* central = new QWidget(this);
  central->setObjectName(QStringLiteral("liteviewer_central"));
  view_ = new MarkdownView(central);
  view_->setObjectName(QStringLiteral("liteviewer_markdown_view"));
  find_bar_ = new FindBar(view_, central);
  auto* layout = new QVBoxLayout(central);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);
  layout->addWidget(view_, 1);
  layout->addWidget(find_bar_);
  setCentralWidget(central);

  // Hidden by default; View > Outline (Ctrl+Shift+O) shows it.
  outline_dock_ = new OutlineDock(view_, this);
  addDockWidget(Qt::LeftDockWidgetArea, outline_dock_);
  outline_dock_->hide();

  statusBar()->setObjectName(QStringLiteral("liteviewer_status_bar"));
  zoom_label_ = new QLabel(this);
  zoom_label_->setObjectName(QStringLiteral("liteviewer_zoom_label"));
  zoom_label_->setToolTip(tr("Zoom (Ctrl+wheel, Ctrl+=, Ctrl+-, Ctrl+0)"));
  statusBar()->addPermanentWidget(zoom_label_);
  UpdateZoomLabel();
  UpdateTitle();
}

void LiteViewerWindow::initMenus() {
  QMenu* file_menu = menuBar()->addMenu(tr("&File"));
  file_menu->setObjectName(QStringLiteral("liteviewer_file_menu"));

  QAction* new_window_action = file_menu->addAction(tr("&New Window"));
  new_window_action->setObjectName(
      QStringLiteral("liteviewer_new_window_action"));
  new_window_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+N")));
  connect(new_window_action, &QAction::triggered, this,
          &LiteViewerWindow::newWindowRequested);

  QAction* open_action = file_menu->addAction(tr("&Open..."));
  open_action->setObjectName(QStringLiteral("liteviewer_open_action"));
  open_action->setShortcut(QKeySequence::Open);
  connect(open_action, &QAction::triggered, this,
          &LiteViewerWindow::ShowOpenDialog);

  recent_menu_ = file_menu->addMenu(tr("Open &Recent"));
  recent_menu_->setObjectName(QStringLiteral("liteviewer_recent_menu"));
  connect(recent_menu_, &QMenu::aboutToShow, this,
          &LiteViewerWindow::RebuildRecentMenu);

  file_menu->addSeparator();
  reload_action_ = file_menu->addAction(tr("Re&load"));
  reload_action_->setObjectName(QStringLiteral("liteviewer_reload_action"));
  reload_action_->setShortcut(QKeySequence(QStringLiteral("F5")));
  connect(reload_action_, &QAction::triggered, this, &LiteViewerWindow::Reload);

  file_menu->addSeparator();
  QAction* close_action = file_menu->addAction(tr("&Close Window"));
  close_action->setObjectName(QStringLiteral("liteviewer_close_window_action"));
  // QKeySequence::Close is Ctrl+F4 on Windows; Ctrl+W works everywhere.
  close_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+W")));
  connect(close_action, &QAction::triggered, this, &QWidget::close);

  QAction* quit_action = file_menu->addAction(tr("&Quit"));
  quit_action->setObjectName(QStringLiteral("liteviewer_quit_action"));
  // QKeySequence::Quit is empty on Windows; spell it out.
  quit_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Q")));
  connect(quit_action, &QAction::triggered, qApp,
          &QApplication::closeAllWindows);

  initEditMenu();
  initViewMenu();
  UpdateActions();
}

void LiteViewerWindow::initEditMenu() {
  QMenu* edit_menu = menuBar()->addMenu(tr("&Edit"));
  edit_menu->setObjectName(QStringLiteral("liteviewer_edit_menu"));

  QAction* find_action = edit_menu->addAction(tr("&Find..."));
  find_action->setObjectName(QStringLiteral("liteviewer_find_action"));
  find_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+F")));
  connect(find_action, &QAction::triggered, find_bar_, &FindBar::Open);

  QAction* next_action = edit_menu->addAction(tr("Find &Next"));
  next_action->setObjectName(QStringLiteral("liteviewer_find_next_action"));
  next_action->setShortcut(QKeySequence(QStringLiteral("F3")));
  connect(next_action, &QAction::triggered, find_bar_, &FindBar::FindNext);

  QAction* previous_action = edit_menu->addAction(tr("Find &Previous"));
  previous_action->setObjectName(
      QStringLiteral("liteviewer_find_previous_action"));
  previous_action->setShortcut(QKeySequence(QStringLiteral("Shift+F3")));
  connect(previous_action, &QAction::triggered, find_bar_,
          &FindBar::FindPrevious);
}

void LiteViewerWindow::initViewMenu() {
  QMenu* view_menu = menuBar()->addMenu(tr("&View"));
  view_menu->setObjectName(QStringLiteral("liteviewer_view_menu"));

  QAction* zoom_in =
      view_menu->addAction(WithShortcutHint(tr("Zoom &In"), "Ctrl+="));
  zoom_in->setObjectName(QStringLiteral("liteviewer_zoom_in_action"));
  connect(zoom_in, &QAction::triggered, view_, &MarkdownView::ZoomIn);
  QAction* zoom_out =
      view_menu->addAction(WithShortcutHint(tr("Zoom &Out"), "Ctrl+-"));
  zoom_out->setObjectName(QStringLiteral("liteviewer_zoom_out_action"));
  connect(zoom_out, &QAction::triggered, view_, &MarkdownView::ZoomOut);
  QAction* zoom_reset =
      view_menu->addAction(WithShortcutHint(tr("&Actual Size"), "Ctrl+0"));
  zoom_reset->setObjectName(QStringLiteral("liteviewer_zoom_reset_action"));
  connect(zoom_reset, &QAction::triggered, view_, &MarkdownView::ResetZoom);

  view_menu->addSeparator();
  QAction* outline_action = outline_dock_->toggleViewAction();
  outline_action->setText(tr("&Outline"));
  outline_action->setObjectName(QStringLiteral("liteviewer_outline_action"));
  outline_action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+O")));
  view_menu->addAction(outline_action);

  view_menu->addSeparator();
  QMenu* theme_menu = view_menu->addMenu(tr("&Theme"));
  theme_menu->setObjectName(QStringLiteral("liteviewer_theme_menu"));

  auto* group = new QActionGroup(this);
  group->setObjectName(QStringLiteral("liteviewer_theme_group"));
  auto add_mode = [this, group, theme_menu](const QString& text,
                                            const QString& object_name,
                                            ThemeMode mode) {
    QAction* action = theme_menu->addAction(text);
    action->setObjectName(object_name);
    action->setCheckable(true);
    group->addAction(action);
    connect(action, &QAction::triggered, this,
            [this, mode] { emit themeModeRequested(mode); });
    return action;
  };
  theme_auto_action_ = add_mode(tr("&Auto (Follow System)"),
                                QStringLiteral("liteviewer_theme_auto_action"),
                                ThemeMode::kAuto);
  theme_light_action_ =
      add_mode(tr("&Light"), QStringLiteral("liteviewer_theme_light_action"),
               ThemeMode::kLight);
  theme_dark_action_ =
      add_mode(tr("&Dark"), QStringLiteral("liteviewer_theme_dark_action"),
               ThemeMode::kDark);
  theme_auto_action_->setChecked(true);
}

void LiteViewerWindow::initSignals() {
  connect(view_, &MarkdownView::renderFinished, this,
          [this](quint64) { OnRenderFinished(); });
  // The widget's own reason text is not localized; build our own message.
  connect(view_, &MarkdownView::loadFailed, this,
          [this](const QString& path, const QString&) { OnLoadFailed(path); });
  connect(view_, &MarkdownView::documentReloaded, this, [this] {
    ShowStatus(
        tr("Reloaded %1").arg(QFileInfo(view_->current_file()).fileName()));
  });
  connect(view_, &MarkdownView::linkClicked, this, &LiteViewerWindow::OpenLink);
  connect(view_, &MarkdownView::zoomChanged, this,
          &LiteViewerWindow::UpdateZoomLabel);
}

bool LiteViewerWindow::OpenFile(const QString& path, const QString& anchor) {
  const QString normalized = NormalizePath(path);
  QString reason;
  if (!CheckReadable(normalized, &reason)) {
    const QString message =
        tr("Cannot open %1: %2").arg(QFileInfo(normalized).fileName(), reason);
    if (!view_->has_document()) {
      ShowPlaceholderText(message);
    }
    ShowStatus(message);
    return false;
  }
  pending_anchor_ = anchor;
  pending_scroll_ = -1;
  return view_->LoadFile(normalized);
}

void LiteViewerWindow::ShowWelcome() {
  ShowPlaceholderText(
      tr("No document open.\n\nOpen a Markdown file with Ctrl+O, or drop one "
         "onto this window."));
  UpdateTitle();
}

void LiteViewerWindow::SetTheme(MarkdownTheme theme) {
  if (view_->theme() == theme) {
    return;
  }
  view_->SetTheme(theme);
  if (!view_->has_document() && view_->pending_file().isEmpty() &&
      !placeholder_text_.isEmpty()) {
    view_->ShowPlaceholder(placeholder_text_);
  }
}

void LiteViewerWindow::SetThemeMode(ThemeMode mode) {
  switch (mode) {
    case ThemeMode::kAuto:
      theme_auto_action_->setChecked(true);
      return;
    case ThemeMode::kLight:
      theme_light_action_->setChecked(true);
      return;
    case ThemeMode::kDark:
      theme_dark_action_->setChecked(true);
      return;
  }
}

void LiteViewerWindow::Reload() {
  const QString file = view_->current_file();
  if (file.isEmpty()) {
    return;
  }
  const int scroll = view_->ScrollPosition();
  if (OpenFile(file)) {
    pending_scroll_ = scroll;
  }
}

void LiteViewerWindow::OpenLink(const QUrl& url) {
  const LinkTarget target = ClassifyLink(url, view_->current_file());
  switch (target.action) {
    case LinkAction::kScrollToAnchor:
      view_->ScrollToAnchor(target.anchor);
      return;
    case LinkAction::kOpenMarkdown:
      OpenFile(target.path, target.anchor);
      return;
    case LinkAction::kOpenExternal:
      if (!QDesktopServices::openUrl(target.url)) {
        ShowStatus(
            tr("Cannot open link: %1").arg(target.url.toDisplayString()));
      }
      return;
    case LinkAction::kIgnore:
      ShowStatus(tr("Link not opened: %1").arg(url.toDisplayString()));
      return;
  }
}

QStringList LiteViewerWindow::DroppedMarkdownFiles(const QMimeData* mime) {
  QStringList paths;
  if (mime == nullptr || !mime->hasUrls()) {
    return paths;
  }
  for (const QUrl& url : mime->urls()) {
    if (url.isLocalFile()) {
      paths.append(url.toLocalFile());
    }
  }
  return MarkdownFilesOnly(paths);
}

void LiteViewerWindow::dragEnterEvent(QDragEnterEvent* event) {
  if (!DroppedMarkdownFiles(event->mimeData()).isEmpty()) {
    event->acceptProposedAction();
    return;
  }
  QMainWindow::dragEnterEvent(event);
}

void LiteViewerWindow::dropEvent(QDropEvent* event) {
  const QStringList paths = DroppedMarkdownFiles(event->mimeData());
  if (paths.isEmpty()) {
    QMainWindow::dropEvent(event);
    return;
  }
  event->acceptProposedAction();
  OpenPathsHere(paths);
}

void LiteViewerWindow::ShowOpenDialog() {
  const QString file = view_->current_file();
  const QString start_dir =
      file.isEmpty() ? QDir::homePath() : QFileInfo(file).absolutePath();
  const QString filters = tr("Markdown files (*.md *.markdown *.mdown *.mkd)") +
                          QStringLiteral(";;") + tr("Text files (*.txt)") +
                          QStringLiteral(";;") + tr("All files (*)");
  const QStringList paths = QFileDialog::getOpenFileNames(
      this, tr("Open Markdown Files"), start_dir, filters);
  OpenPathsHere(paths);
}

void LiteViewerWindow::OpenPathsHere(const QStringList& paths) {
  if (paths.isEmpty()) {
    return;
  }
  OpenFile(paths.first());
  if (paths.size() > 1) {
    emit openPathsRequested(paths.mid(1));
  }
}

void LiteViewerWindow::RebuildRecentMenu() {
  recent_menu_->clear();
  const QStringList entries =
      recent_files_ != nullptr ? recent_files_->entries() : QStringList();
  if (entries.isEmpty()) {
    QAction* empty = recent_menu_->addAction(tr("No Recent Files"));
    empty->setEnabled(false);
    return;
  }
  for (int i = 0; i < entries.size(); ++i) {
    const QString& path = entries[i];
    const QString name = EscapeMnemonic(QFileInfo(path).fileName());
    const QString text =
        i < kMaxMnemonic ? QStringLiteral("&%1 %2").arg(i + 1).arg(name) : name;
    QAction* action = recent_menu_->addAction(text);
    action->setStatusTip(QDir::toNativeSeparators(path));
    action->setToolTip(QDir::toNativeSeparators(path));
    connect(action, &QAction::triggered, this, [this, path] {
      if (!OpenFile(path)) {
        emit recentFileUnavailable(path);
      }
    });
  }
  recent_menu_->addSeparator();
  QAction* clear = recent_menu_->addAction(tr("&Clear Recent Files"));
  clear->setObjectName(QStringLiteral("liteviewer_clear_recent_action"));
  connect(clear, &QAction::triggered, this,
          &LiteViewerWindow::clearRecentRequested);
}

void LiteViewerWindow::OnRenderFinished() {
  placeholder_text_.clear();
  // Match numbers belong to the previous render.
  find_bar_->ResetStatus();
  UpdateTitle();
  UpdateActions();
  if (!pending_anchor_.isEmpty()) {
    view_->ScrollToAnchor(pending_anchor_);
  } else if (pending_scroll_ >= 0) {
    view_->SetScrollPosition(pending_scroll_);
  }
  pending_anchor_.clear();
  pending_scroll_ = -1;

  const QString file = NormalizePath(view_->current_file());
  if (!file.isEmpty() && file != reported_file_) {
    reported_file_ = file;
    emit documentOpened(file);
  }
}

void LiteViewerWindow::OnLoadFailed(const QString& path) {
  const QString name = QFileInfo(path).fileName();
  const bool reload_failed =
      view_->has_document() &&
      NormalizePath(path) == NormalizePath(view_->current_file());
  ShowStatus(
      reload_failed
          ? tr("Could not reload %1; showing the previous version.").arg(name)
          : tr("Cannot open %1.").arg(name));
  UpdateTitle();
  UpdateActions();
}

void LiteViewerWindow::ShowStatus(const QString& message) {
  statusBar()->showMessage(message, kStatusTimeoutMs);
}

void LiteViewerWindow::ShowPlaceholderText(const QString& text) {
  placeholder_text_ = text;
  view_->ShowPlaceholder(text);
}

void LiteViewerWindow::UpdateTitle() {
  const QString file = view_->current_file();
  if (file.isEmpty()) {
    setWindowTitle(QStringLiteral("mdview"));
    return;
  }
  setWindowTitle(tr("%1 - mdview").arg(QFileInfo(file).fileName()));
}

void LiteViewerWindow::UpdateZoomLabel() {
  zoom_label_->setText(tr("%1%").arg(qRound(view_->zoom() * 100.0)));
}

void LiteViewerWindow::UpdateActions() {
  reload_action_->setEnabled(!view_->current_file().isEmpty());
}
