#include "liteviewer_window.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QKeySequence>
#include <QLabel>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QPalette>
#include <QPrintDialog>
#include <QPrinter>
#include <QStatusBar>
#include <QToolBar>
#include <QVBoxLayout>

#include "document_files.h"
#include "find_bar.h"
#include "fonts_dialog.h"
#include "link_target.h"
#include "markdown_view.h"
#include "outline_dock.h"
#include "recent_files.h"
#include "svg_icons.h"

// Set by CMake from project(VERSION); the fallback keeps odd builds compiling.
#ifndef QLITEMD_VERSION
#define QLITEMD_VERSION "dev"
#endif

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

  // Keys (scrolling, Ctrl+C) go to the page from the start.
  view_->setFocus(Qt::OtherFocusReason);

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

  open_action_ = file_menu->addAction(tr("&Open..."));
  open_action_->setObjectName(QStringLiteral("liteviewer_open_action"));
  open_action_->setShortcut(QKeySequence::Open);
  connect(open_action_, &QAction::triggered, this,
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
  print_action_ = file_menu->addAction(tr("&Print..."));
  print_action_->setObjectName(QStringLiteral("liteviewer_print_action"));
  print_action_->setShortcut(QKeySequence(QStringLiteral("Ctrl+P")));
  connect(print_action_, &QAction::triggered, this,
          &LiteViewerWindow::ShowPrintDialog);
  export_action_ = file_menu->addAction(tr("&Export as HTML..."));
  export_action_->setObjectName(QStringLiteral("liteviewer_export_action"));
  export_action_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+E")));
  connect(export_action_, &QAction::triggered, this,
          &LiteViewerWindow::ShowExportDialog);

  file_menu->addSeparator();
  reopen_action_ = file_menu->addAction(tr("Reopen Last File at &Startup"));
  reopen_action_->setObjectName(QStringLiteral("liteviewer_reopen_action"));
  reopen_action_->setCheckable(true);
  reopen_action_->setChecked(true);
  connect(reopen_action_, &QAction::triggered, this,
          &LiteViewerWindow::reopenLastFileToggled);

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
  initGoMenu();
  initHelpMenu();
  initToolBar();
  UpdateActions();
}

void LiteViewerWindow::initEditMenu() {
  QMenu* edit_menu = menuBar()->addMenu(tr("&Edit"));
  edit_menu->setObjectName(QStringLiteral("liteviewer_edit_menu"));

  find_action_ = edit_menu->addAction(tr("&Find..."));
  find_action_->setObjectName(QStringLiteral("liteviewer_find_action"));
  find_action_->setShortcut(QKeySequence(QStringLiteral("Ctrl+F")));
  connect(find_action_, &QAction::triggered, find_bar_, &FindBar::Open);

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

  zoom_in_action_ =
      view_menu->addAction(WithShortcutHint(tr("Zoom &In"), "Ctrl+="));
  zoom_in_action_->setObjectName(QStringLiteral("liteviewer_zoom_in_action"));
  zoom_in_action_->setToolTip(tr("Zoom in (Ctrl+=)"));
  connect(zoom_in_action_, &QAction::triggered, view_, &MarkdownView::ZoomIn);
  zoom_out_action_ =
      view_menu->addAction(WithShortcutHint(tr("Zoom &Out"), "Ctrl+-"));
  zoom_out_action_->setObjectName(QStringLiteral("liteviewer_zoom_out_action"));
  zoom_out_action_->setToolTip(tr("Zoom out (Ctrl+-)"));
  connect(zoom_out_action_, &QAction::triggered, view_, &MarkdownView::ZoomOut);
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
  auto add_switch = [this, view_menu](const QString& text,
                                      const QString& object_name) {
    QAction* action = view_menu->addAction(text);
    action->setObjectName(object_name);
    action->setCheckable(true);
    connect(action, &QAction::triggered, this,
            [this] { emit viewOptionsRequested(view_options()); });
    return action;
  };
  line_numbers_action_ =
      add_switch(tr("Code &Line Numbers"),
                 QStringLiteral("liteviewer_line_numbers_action"));
  formulas_action_ = add_switch(tr("Render &Formulas"),
                                QStringLiteral("liteviewer_formulas_action"));
  mermaid_action_ = add_switch(tr("Render &Mermaid Diagrams"),
                               QStringLiteral("liteviewer_mermaid_action"));
  github_admonitions_action_ =
      add_switch(tr("&GitHub-Style Admonitions"),
                 QStringLiteral("liteviewer_github_admonitions_action"));
  SetViewOptions(ViewOptions());

  QAction* fonts_action = view_menu->addAction(tr("F&onts..."));
  fonts_action->setObjectName(QStringLiteral("liteviewer_fonts_action"));
  connect(fonts_action, &QAction::triggered, this,
          &LiteViewerWindow::ShowFontsDialog);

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
  connect(outline_dock_, &QDockWidget::visibilityChanged, this,
          &LiteViewerWindow::NotifyLayoutChanged);
  connect(outline_dock_, &OutlineDock::headingActivated, this,
          &LiteViewerWindow::NavigateToAnchor);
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

bool LiteViewerWindow::OpenFileAt(const QString& path, int scroll) {
  if (!OpenFile(path)) {
    return false;
  }
  pending_scroll_ = scroll;
  return true;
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

void LiteViewerWindow::SetViewOptions(const ViewOptions& options) {
  line_numbers_action_->setChecked(options.code_line_numbers);
  formulas_action_->setChecked(options.formulas);
  mermaid_action_->setChecked(options.mermaid);
  github_admonitions_action_->setChecked(options.github_admonitions);
  fonts_ = options.fonts;
  // Each setter re-renders only when its value changes.
  view_->SetCodeLineNumbers(options.code_line_numbers);
  view_->SetFormulaRenderingEnabled(options.formulas);
  view_->SetMermaidRenderingEnabled(options.mermaid);
  view_->SetAdmonitionMode(options.github_admonitions
                               ? MarkdownAdmonitionMode::kGithub
                               : MarkdownAdmonitionMode::kMpe);
  view_->SetDocumentFonts(LiteViewerDocumentFonts(options.fonts));
}

ViewOptions LiteViewerWindow::view_options() const {
  ViewOptions options;
  options.code_line_numbers = line_numbers_action_->isChecked();
  options.formulas = formulas_action_->isChecked();
  options.mermaid = mermaid_action_->isChecked();
  options.github_admonitions = github_admonitions_action_->isChecked();
  options.fonts = fonts_;
  return options;
}

void LiteViewerWindow::ShowFontsDialog() {
  const ViewOptions original = view_options();
  FontsDialog dialog(original.fonts, LiteViewerDocumentFonts(MarkdownFonts()),
                     this);
  connect(&dialog, &FontsDialog::fontsChanged, this,
          [this](const MarkdownFonts& fonts) {
            ViewOptions options = view_options();
            options.fonts = fonts;
            emit viewOptionsRequested(options);
          });
  if (dialog.exec() != QDialog::Accepted && view_options() != original) {
    emit viewOptionsRequested(original);
  }
}

void LiteViewerWindow::SetReopenLastFile(bool enabled) {
  reopen_action_->setChecked(enabled);
}

bool LiteViewerWindow::PrintTo(QPrinter* printer) {
  if (!view_->has_document() || view_->is_rendering()) {
    ShowStatus(tr("Nothing to print yet."));
    return false;
  }
  view_->Print(printer);
  return true;
}

bool LiteViewerWindow::ExportHtmlTo(const QString& path) {
  QString error;
  if (!view_->ExportHtml(path, &error)) {
    ShowStatus(tr("Export failed: %1").arg(error));
    return false;
  }
  ShowStatus(tr("Exported %1").arg(QDir::toNativeSeparators(path)));
  return true;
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
  OpenFileAt(file, view_->ScrollPosition());
}

void LiteViewerWindow::OpenLink(const QUrl& url) {
  const LinkTarget target = ClassifyLink(url, view_->current_file());
  switch (target.action) {
    case LinkAction::kScrollToAnchor:
      NavigateToAnchor(target.anchor);
      return;
    case LinkAction::kOpenMarkdown:
      NavigateToFile(target.path, target.anchor);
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

void LiteViewerWindow::initGoMenu() {
  QMenu* go_menu = menuBar()->addMenu(tr("&Go"));
  go_menu->setObjectName(QStringLiteral("liteviewer_go_menu"));

  back_action_ = go_menu->addAction(tr("&Back"));
  back_action_->setObjectName(QStringLiteral("liteviewer_back_action"));
  back_action_->setShortcuts(QKeySequence::Back);
  back_action_->setToolTip(tr("Back (Alt+Left)"));
  connect(back_action_, &QAction::triggered, this, &LiteViewerWindow::GoBack);

  forward_action_ = go_menu->addAction(tr("&Forward"));
  forward_action_->setObjectName(QStringLiteral("liteviewer_forward_action"));
  forward_action_->setShortcuts(QKeySequence::Forward);
  forward_action_->setToolTip(tr("Forward (Alt+Right)"));
  connect(forward_action_, &QAction::triggered, this,
          &LiteViewerWindow::GoForward);
}

void LiteViewerWindow::initHelpMenu() {
  QMenu* help_menu = menuBar()->addMenu(tr("&Help"));
  help_menu->setObjectName(QStringLiteral("liteviewer_help_menu"));
  QAction* about = help_menu->addAction(tr("&About qtmdview"));
  about->setObjectName(QStringLiteral("liteviewer_about_action"));
  connect(about, &QAction::triggered, this, &LiteViewerWindow::ShowAbout);
  QAction* about_qt = help_menu->addAction(tr("About &Qt"));
  about_qt->setObjectName(QStringLiteral("liteviewer_about_qt_action"));
  connect(about_qt, &QAction::triggered, qApp, &QApplication::aboutQt);
}

void LiteViewerWindow::initToolBar() {
  tool_bar_ = addToolBar(tr("Toolbar"));
  tool_bar_->setObjectName(QStringLiteral("liteviewer_tool_bar"));
  tool_bar_->setMovable(false);
  tool_bar_->setIconSize(QSize(20, 20));
  open_action_->setToolTip(tr("Open (Ctrl+O)"));
  find_action_->setToolTip(tr("Find (Ctrl+F)"));
  tool_bar_->addAction(open_action_);
  tool_bar_->addSeparator();
  tool_bar_->addAction(back_action_);
  tool_bar_->addAction(forward_action_);
  tool_bar_->addSeparator();
  tool_bar_->addAction(zoom_out_action_);
  tool_bar_->addAction(zoom_in_action_);
  tool_bar_->addSeparator();
  tool_bar_->addAction(find_action_);
  QAction* outline_action = outline_dock_->toggleViewAction();
  outline_action->setToolTip(tr("Outline (Ctrl+Shift+O)"));
  tool_bar_->addAction(outline_action);

  // View > Toolbar; its visibility is part of the saved window state.
  QAction* toggle = tool_bar_->toggleViewAction();
  toggle->setText(tr("&Toolbar"));
  toggle->setObjectName(QStringLiteral("liteviewer_toolbar_action"));
  if (QMenu* view_menu = menuBar()->findChild<QMenu*>(
          QStringLiteral("liteviewer_view_menu"))) {
    QAction* first = view_menu->actions().value(0);
    view_menu->insertAction(first, toggle);
    view_menu->insertSeparator(first);
  }
  connect(tool_bar_, &QToolBar::visibilityChanged, this,
          &LiteViewerWindow::NotifyLayoutChanged);
  UpdateIcons();
}

void LiteViewerWindow::UpdateIcons() {
  if (tool_bar_ == nullptr) {
    return;
  }
  // Colors come from the palette, so icons follow the desktop's light/dark
  // look like the rest of the window chrome.
  const QPalette& colors = tool_bar_->palette();
  const QColor color = colors.color(QPalette::Active, QPalette::ButtonText);
  const QColor disabled =
      colors.color(QPalette::Disabled, QPalette::ButtonText);
  open_action_->setIcon(ToolbarIcon(QStringLiteral("open"), color, disabled));
  back_action_->setIcon(ToolbarIcon(QStringLiteral("back"), color, disabled));
  forward_action_->setIcon(
      ToolbarIcon(QStringLiteral("forward"), color, disabled));
  zoom_in_action_->setIcon(
      ToolbarIcon(QStringLiteral("zoom-in"), color, disabled));
  zoom_out_action_->setIcon(
      ToolbarIcon(QStringLiteral("zoom-out"), color, disabled));
  find_action_->setIcon(ToolbarIcon(QStringLiteral("find"), color, disabled));
  outline_dock_->toggleViewAction()->setIcon(
      ToolbarIcon(QStringLiteral("outline"), color, disabled));
}

void LiteViewerWindow::ShowAbout() {
  QMessageBox box(this);
  box.setObjectName(QStringLiteral("liteviewer_about_box"));
  box.setWindowTitle(tr("About qtmdview"));
  box.setIconPixmap(AppIcon().pixmap(64, 64));
  box.setTextFormat(Qt::RichText);
  box.setText(
      tr("<h3>qtmdview %1</h3>"
         "<p>A lightweight Markdown viewer built on qlitemd.</p>"
         "<p>Qt %2 (built with %3)</p>"
         "<p>qtmdview and qlitemd are released under the MIT license. "
         "Third-party components (md4c, litehtml, QuickJS, highlight.js, "
         "MathJax, Mermaid and others) keep their own licenses; see the "
         "NOTICE file that ships with qlitemd.</p>")
          .arg(QStringLiteral(QLITEMD_VERSION), QString::fromLatin1(qVersion()),
               QStringLiteral(QT_VERSION_STR)));
  box.exec();
}

bool LiteViewerWindow::NavigateToFile(const QString& path,
                                      const QString& anchor) {
  const ReadingLocation here = CurrentLocation();
  if (!OpenFile(path, anchor)) {
    return false;
  }
  history_.Push(here);
  UpdateActions();
  return true;
}

void LiteViewerWindow::NavigateToAnchor(const QString& anchor) {
  history_.Push(CurrentLocation());
  view_->ScrollToAnchor(anchor);
  UpdateActions();
}

void LiteViewerWindow::GoBack() {
  if (const auto target = history_.Back(CurrentLocation())) {
    GoTo(*target);
  }
  UpdateActions();
}

void LiteViewerWindow::GoForward() {
  if (const auto target = history_.Forward(CurrentLocation())) {
    GoTo(*target);
  }
  UpdateActions();
}

ReadingLocation LiteViewerWindow::CurrentLocation() const {
  ReadingLocation location;
  location.path = NormalizePath(view_->current_file());
  location.scroll = location.path.isEmpty() ? 0 : view_->ScrollPosition();
  return location;
}

void LiteViewerWindow::GoTo(const ReadingLocation& location) {
  if (location.path == NormalizePath(view_->current_file())) {
    view_->SetScrollPosition(location.scroll);
    return;
  }
  // A file that vanished since: OpenFile says why in the status bar.
  OpenFileAt(location.path, location.scroll);
}

void LiteViewerWindow::closeEvent(QCloseEvent* event) {
  closing_ = true;
  emit closing();
  QMainWindow::closeEvent(event);
}

void LiteViewerWindow::moveEvent(QMoveEvent* event) {
  QMainWindow::moveEvent(event);
  NotifyLayoutChanged();
}

void LiteViewerWindow::resizeEvent(QResizeEvent* event) {
  QMainWindow::resizeEvent(event);
  NotifyLayoutChanged();
}

void LiteViewerWindow::changeEvent(QEvent* event) {
  QMainWindow::changeEvent(event);
  if (event->type() == QEvent::PaletteChange) {
    UpdateIcons();
  }
  if (event->type() == QEvent::ActivationChange && isActiveWindow()) {
    emit activated();
  }
}

void LiteViewerWindow::NotifyLayoutChanged() {
  // Construction, restoreState() before show(), and closing all fire these
  // events too; only a visible window's layout is the user's.
  if (isVisible() && !closing_) {
    emit layoutChanged();
  }
}

void LiteViewerWindow::ShowPrintDialog() {
  QPrinter printer(QPrinter::HighResolution);
  QPrintDialog dialog(&printer, this);
  dialog.setObjectName(QStringLiteral("liteviewer_print_dialog"));
  if (dialog.exec() == QDialog::Accepted) {
    PrintTo(&printer);
  }
}

void LiteViewerWindow::ShowExportDialog() {
  const QFileInfo source(view_->current_file());
  const QString suggested =
      source.fileName().isEmpty()
          ? QDir::home().filePath(QStringLiteral("document.html"))
          : source.dir().filePath(source.completeBaseName() +
                                  QStringLiteral(".html"));
  const QString path = QFileDialog::getSaveFileName(
      this, tr("Export as HTML"), suggested, tr("HTML files (*.html *.htm)"));
  if (!path.isEmpty()) {
    ExportHtmlTo(path);
  }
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
  NavigateToFile(paths.first());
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
      if (!NavigateToFile(path)) {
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
    setWindowTitle(QStringLiteral("qtmdview"));
    return;
  }
  setWindowTitle(tr("%1 - qtmdview").arg(QFileInfo(file).fileName()));
}

void LiteViewerWindow::UpdateZoomLabel() {
  zoom_label_->setText(tr("%1%").arg(qRound(view_->zoom() * 100.0)));
}

void LiteViewerWindow::UpdateActions() {
  reload_action_->setEnabled(!view_->current_file().isEmpty());
  const bool has_document = view_->has_document();
  print_action_->setEnabled(has_document);
  export_action_->setEnabled(has_document);
  if (back_action_ != nullptr) {
    back_action_->setEnabled(history_.CanGoBack());
    forward_action_->setEnabled(history_.CanGoForward());
  }
}
