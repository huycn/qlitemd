#include <memory>

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QStringList>
#include <QTimer>
#include <QtGlobal>

#include "liteviewer_app.h"
#include "liteviewer_window.h"
#include "markdown_view.h"

namespace {

constexpr int kExitOk = 0;
constexpr int kExitRenderFailed = 1;
constexpr int kExitTimeout = 2;
constexpr int kExitUsage = 64;
constexpr int kCheckTimeoutMs = 60000;

// --smoke / --screenshot: render the first file in one window, then exit.
// A standalone window (no LiteViewerApp) keeps checks from touching the
// user's settings or recent files. Exits are queued because LoadFile can fail
// synchronously, before exec().
int RunCheck(QApplication& app, const QString& file,
             const QString& screenshot_path) {
  auto window = std::make_unique<LiteViewerWindow>();
  window->show();
  MarkdownView* view = window->view();
  // Connect before loading: a cache hit can commit synchronously.
  QObject::connect(
      view, &MarkdownView::renderFinished, &app,
      [&app, view, screenshot_path](quint64) {
        // Short delay so the committed page is painted before grabbing.
        QTimer::singleShot(100, &app, [&app, view, screenshot_path] {
          if (screenshot_path.isEmpty()) {
            app.exit(view->has_document() ? kExitOk : kExitRenderFailed);
            return;
          }
          const bool saved = view->grab().save(screenshot_path);
          app.exit(saved ? kExitOk : kExitRenderFailed);
        });
      },
      Qt::QueuedConnection);
  QObject::connect(
      view, &MarkdownView::loadFailed, &app,
      [&app](const QString&, const QString&) { app.exit(kExitRenderFailed); },
      Qt::QueuedConnection);
  QTimer::singleShot(kCheckTimeoutMs, &app, [&app] { app.exit(kExitTimeout); });

  if (!window->OpenFile(file)) {
    return kExitRenderFailed;
  }
  return app.exec();
}

}  // namespace

int main(int argc, char* argv[]) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
  QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
  QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
  QApplication app(argc, argv);
  QCoreApplication::setOrganizationName(QStringLiteral("qlitemd"));
  QCoreApplication::setApplicationName(QStringLiteral("mdview"));

  QCommandLineParser parser;
  parser.setApplicationDescription(
      QCoreApplication::translate("main", "Lightweight Markdown viewer."));
  parser.addHelpOption();
  parser.addPositionalArgument(
      QStringLiteral("files"),
      QCoreApplication::translate("main",
                                  "Markdown files to open, one window each."),
      QStringLiteral("[files...]"));
  QCommandLineOption smoke_option(
      QStringLiteral("smoke"),
      QCoreApplication::translate(
          "main", "Render the first file, then exit (0 = rendered)."));
  parser.addOption(smoke_option);
  QCommandLineOption screenshot_option(
      QStringLiteral("screenshot"),
      QCoreApplication::translate(
          "main", "Render the first file, save a PNG to <path>, then exit."),
      QStringLiteral("path"));
  parser.addOption(screenshot_option);
  parser.process(app);

  const QStringList files = parser.positionalArguments();
  const QString screenshot_path = parser.value(screenshot_option);
  if (parser.isSet(smoke_option) || !screenshot_path.isEmpty()) {
    if (files.isEmpty()) {
      qCritical("mdview: --smoke and --screenshot need a file argument");
      return kExitUsage;
    }
    return RunCheck(app, files.first(), screenshot_path);
  }

  // Declared after QApplication so its windows are destroyed first.
  LiteViewerApp liteviewer;
  liteviewer.OpenPaths(files);
  return app.exec();
}
