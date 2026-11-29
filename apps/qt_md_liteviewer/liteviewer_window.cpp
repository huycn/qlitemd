#include "liteviewer_window.h"

#include <QFileInfo>
#include <QStatusBar>

#include "markdown_view.h"

LiteViewerWindow::LiteViewerWindow(QWidget* parent) : QMainWindow(parent) {
  initUi();
  initSignals();
}

LiteViewerWindow::~LiteViewerWindow() = default;

void LiteViewerWindow::initUi() {
  setObjectName(QStringLiteral("liteviewer_window"));
  setAttribute(Qt::WA_DeleteOnClose);
  resize(900, 700);

  view_ = new MarkdownView(this);
  view_->setObjectName(QStringLiteral("liteviewer_markdown_view"));
  setCentralWidget(view_);

  statusBar()->setObjectName(QStringLiteral("liteviewer_status_bar"));
  UpdateTitle();
}

void LiteViewerWindow::initSignals() {
  // The title follows the committed document, so it never names a file that
  // is still rendering or that failed to load.
  connect(view_, &MarkdownView::renderFinished, this,
          [this](quint64) { UpdateTitle(); });
  connect(
      view_, &MarkdownView::loadFailed, this,
      [this](const QString& path, const QString& reason) {
        statusBar()->showMessage(
            tr("Cannot open %1: %2").arg(QFileInfo(path).fileName(), reason));
        UpdateTitle();
      });
}

bool LiteViewerWindow::OpenFile(const QString& path) {
  return view_->LoadFile(QFileInfo(path).absoluteFilePath());
}

void LiteViewerWindow::ShowWelcome() {
  view_->ShowPlaceholder(
      tr("No document open.\n\nStart mdview with a Markdown file: "
         "mdview <file.md>"));
  UpdateTitle();
}

void LiteViewerWindow::UpdateTitle() {
  const QString file = view_->current_file();
  if (file.isEmpty()) {
    setWindowTitle(QStringLiteral("mdview"));
    return;
  }
  setWindowTitle(tr("%1 - mdview").arg(QFileInfo(file).fileName()));
}
