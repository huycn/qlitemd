#include <memory>

#include <QApplication>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDir>
#include <QStringList>
#include <QTimer>
#include <QtGlobal>

#include "handoff_message.h"
#include "instance_security.h"
#include "liteviewer_app.h"
#include "liteviewer_window.h"
#include "markdown_view.h"
#include "single_instance.h"
#include "svg_icons.h"
#include "theme_follower.h"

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
             const QString& screenshot_path, ThemeMode theme_mode) {
  auto window = std::make_unique<LiteViewerWindow>();
  const ThemeFollower follower;
  window->SetThemeMode(theme_mode);
  window->SetTheme(ResolveTheme(theme_mode, follower.system_dark()));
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
  // Read before QApplication: on Wayland the platform plugin may consume it.
  const QString activation_token = qEnvironmentVariable("XDG_ACTIVATION_TOKEN");
  QApplication app(argc, argv);
  QCoreApplication::setOrganizationName(QStringLiteral("qlitemd"));
  QCoreApplication::setApplicationName(QStringLiteral("qtmdview"));
  QApplication::setWindowIcon(AppIcon());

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
  QCommandLineOption new_instance_option(
      QStringLiteral("new-instance"),
      QCoreApplication::translate(
          "main",
          "Run a separate process instead of handing the files to the "
          "running qtmdview. Implied by --smoke and --screenshot."));
  parser.addOption(new_instance_option);
  QCommandLineOption theme_option(
      QStringLiteral("theme"),
      QCoreApplication::translate(
          "main",
          "Theme for this run: auto, light or dark. Not saved; ignored when "
          "the files go to a running qtmdview."),
      QStringLiteral("mode"));
  parser.addOption(theme_option);
  parser.process(app);

  ThemeMode theme_mode = ThemeMode::kAuto;
  const bool theme_set = parser.isSet(theme_option);
  if (theme_set && !ParseThemeMode(parser.value(theme_option), &theme_mode)) {
    qCritical("qtmdview: --theme takes auto, light or dark");
    return kExitUsage;
  }

  const QStringList files = parser.positionalArguments();
  const QString screenshot_path = parser.value(screenshot_option);
  if (parser.isSet(smoke_option) || !screenshot_path.isEmpty()) {
    if (files.isEmpty()) {
      qCritical("qtmdview: --smoke and --screenshot need a file argument");
      return kExitUsage;
    }
    return RunCheck(app, files.first(), screenshot_path, theme_mode);
  }

  std::unique_ptr<SingleInstance> instance;
  if (!parser.isSet(new_instance_option)) {
    instance = std::make_unique<SingleInstance>(
        DefaultInstanceEndpoint(QDir::homePath()));
    HandoffMessage message;
    message.cwd = QDir::currentPath();
    message.files = files;
    message.activation_token = activation_token;
    if (instance->Start(message) == InstanceRole::kForwarded) {
      return kExitOk;
    }
  }

  // Declared after QApplication so its windows are destroyed first.
  LiteViewerApp liteviewer;
  if (theme_set) {
    liteviewer.SetThemeMode(theme_mode, /*remember=*/false);
  }
  if (instance != nullptr) {
    QObject::connect(instance.get(), &SingleInstance::messageReceived,
                     &liteviewer, &LiteViewerApp::OpenHandoff);
  }
  liteviewer.OpenStartup(files);
  return app.exec();
}
