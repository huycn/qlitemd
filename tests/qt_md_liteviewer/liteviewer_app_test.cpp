#include "liteviewer_app.h"

#include <functional>

#include <QApplication>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QMimeData>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QUrl>

#include <gtest/gtest.h>

#include "document_files.h"
#include "liteviewer_window.h"
#include "markdown_view.h"

int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  // Keep settings (recent files) and render caches away from the user's.
  QStandardPaths::setTestModeEnabled(true);
  QTemporaryDir settings_dir;
  QCoreApplication::setOrganizationName(QStringLiteral("qlitemd-tests"));
  QCoreApplication::setApplicationName(QStringLiteral("liteviewer-app-test"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope,
                     settings_dir.path());
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

namespace {

constexpr int kRenderTimeoutMs = 30000;

QString WriteFile(const QTemporaryDir& dir, const QString& name,
                  const QByteArray& content) {
  const QString path = dir.filePath(name);
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    return {};
  }
  file.write(content);
  return NormalizePath(path);
}

// Runs |action| and waits for the view to commit a render.
bool RunAndWaitForRender(LiteViewerWindow* window,
                         const std::function<void()>& action) {
  QSignalSpy finished(window->view(), &MarkdownView::renderFinished);
  action();
  // A cache hit may commit synchronously, before the spy can wait.
  return !finished.isEmpty() || finished.wait(kRenderTimeoutMs);
}

bool OpenAndWait(LiteViewerWindow* window, const QString& path) {
  bool opened = false;
  const bool rendered =
      RunAndWaitForRender(window, [&] { opened = window->OpenFile(path); });
  return opened && rendered;
}

QString StatusText(LiteViewerWindow* window) {
  return window->statusBar()->currentMessage();
}

// Sends a DragEnter and returns whether the window accepted it. Qt only
// delivers a Drop to the widget that accepted the DragEnter, so drops need
// this first. The QPoint constructor exists in every supported Qt; recent
// Qt 6 deprecates it in favour of QPointF, which Qt 5 lacks.
bool SendDragEnter(LiteViewerWindow* window, const QMimeData* mime) {
  QT_WARNING_PUSH
  QT_WARNING_DISABLE_DEPRECATED
  QDragEnterEvent event(QPoint(10, 10), Qt::CopyAction, mime, Qt::LeftButton,
                        Qt::NoModifier);
  QT_WARNING_POP
  QCoreApplication::sendEvent(window, &event);
  return event.isAccepted();
}

bool HasHeading(const MarkdownView* view, const QString& text) {
  for (const MarkdownHeading& heading : view->outline()) {
    if (heading.text == text) {
      return true;
    }
  }
  return false;
}

}  // namespace

TEST(LiteViewerApp, NoPathsOpensOneWelcomeWindow) {
  LiteViewerApp liteviewer;
  const QList<LiteViewerWindow*> opened = liteviewer.OpenPaths({});
  ASSERT_EQ(opened.size(), 1);
  EXPECT_EQ(liteviewer.windows(), opened);
  EXPECT_FALSE(opened.first()->view()->has_document());
  EXPECT_EQ(opened.first()->windowTitle(), QStringLiteral("mdview"));
}

TEST(LiteViewerApp, OneWindowPerPathInOrder) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString first = WriteFile(dir, QStringLiteral("first.md"), "# One\n");
  const QString second = WriteFile(dir, QStringLiteral("second.md"), "# Two\n");

  LiteViewerApp liteviewer;
  const QList<LiteViewerWindow*> opened = liteviewer.OpenPaths({first, second});
  ASSERT_EQ(opened.size(), 2);
  EXPECT_NE(opened[0], opened[1]);
  EXPECT_EQ(liteviewer.windows(), opened);
}

TEST(LiteViewerApp, TitleFollowsRenderedFile) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path =
      WriteFile(dir, QStringLiteral("notes.md"), "# Notes\n\nHello.\n");

  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));
  EXPECT_TRUE(window->view()->has_document());
  EXPECT_EQ(window->windowTitle(), QStringLiteral("notes.md - mdview"));
}

TEST(LiteViewerApp, MissingFileKeepsDefaultTitle) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  EXPECT_FALSE(window->OpenFile(dir.filePath(QStringLiteral("missing.md"))));
  EXPECT_FALSE(window->view()->has_document());
  EXPECT_EQ(window->windowTitle(), QStringLiteral("mdview"));
  EXPECT_TRUE(StatusText(window).contains(QStringLiteral("missing.md")));
}

TEST(LiteViewerApp, ClosedWindowLeavesList) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* first = liteviewer.NewWindow();
  LiteViewerWindow* second = liteviewer.NewWindow();
  ASSERT_EQ(liteviewer.windows().size(), 2);

  first->close();
  // WA_DeleteOnClose defers the delete; flush it as the event loop would.
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  const QList<LiteViewerWindow*> remaining = liteviewer.windows();
  ASSERT_EQ(remaining.size(), 1);
  EXPECT_EQ(remaining.first(), second);
}

TEST(LiteViewerWindow, FailedOpenKeepsPreviousDocument) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("a.md"), "# Alpha\n");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));

  EXPECT_FALSE(window->OpenFile(dir.filePath(QStringLiteral("gone.md"))));
  EXPECT_TRUE(window->view()->has_document());
  EXPECT_EQ(window->view()->current_file(), path);
  EXPECT_EQ(window->windowTitle(), QStringLiteral("a.md - mdview"));
  EXPECT_TRUE(StatusText(window).contains(QStringLiteral("gone.md")));
}

TEST(LiteViewerWindow, MarkdownLinkOpensInSameWindow) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString first = WriteFile(dir, QStringLiteral("a.md"), "# Alpha\n");
  const QString second =
      WriteFile(dir, QStringLiteral("b.md"), "# Beta\n\n## Details\n");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, first));

  QUrl link = QUrl::fromLocalFile(second);
  link.setFragment(QStringLiteral("details"));
  ASSERT_TRUE(RunAndWaitForRender(window, [&] { window->OpenLink(link); }));
  EXPECT_EQ(window->view()->current_file(), second);
  EXPECT_EQ(liteviewer.windows().size(), 1);
}

TEST(LiteViewerWindow, BrokenMarkdownLinkKeepsDocument) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("a.md"), "# Alpha\n");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));

  window->OpenLink(QUrl::fromLocalFile(dir.filePath(QStringLiteral("no.md"))));
  EXPECT_EQ(window->view()->current_file(), path);
  EXPECT_TRUE(StatusText(window).contains(QStringLiteral("no.md")));
}

TEST(LiteViewerWindow, UnsupportedLinkOnlyReportsInStatusBar) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("a.md"), "# Alpha\n");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));

  window->OpenLink(
      QUrl::fromLocalFile(dir.filePath(QStringLiteral("manual.pdf"))));
  EXPECT_EQ(window->view()->current_file(), path);
  EXPECT_TRUE(StatusText(window).contains(QStringLiteral("manual.pdf")));
}

TEST(LiteViewerWindow, DragEnterAcceptsOnlyMarkdown) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  QMimeData markdown;
  markdown.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/x.png")),
                    QUrl::fromLocalFile(QStringLiteral("/tmp/x.md"))});
  EXPECT_TRUE(SendDragEnter(window, &markdown));
  QMimeData image;
  image.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/x.png"))});
  EXPECT_FALSE(SendDragEnter(window, &image));
}

TEST(LiteViewerWindow, DroppedMarkdownFilesFiltersByType) {
  QMimeData mixed;
  mixed.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/x.png")),
                 QUrl::fromLocalFile(QStringLiteral("/tmp/b.md")),
                 QUrl(QStringLiteral("https://example.com/c.md")),
                 QUrl::fromLocalFile(QStringLiteral("/tmp/a.txt"))});
  EXPECT_EQ(
      LiteViewerWindow::DroppedMarkdownFiles(&mixed),
      QStringList(
          {QUrl::fromLocalFile(QStringLiteral("/tmp/b.md")).toLocalFile(),
           QUrl::fromLocalFile(QStringLiteral("/tmp/a.txt")).toLocalFile()}));

  QMimeData image;
  image.setUrls({QUrl::fromLocalFile(QStringLiteral("/tmp/x.png"))});
  EXPECT_TRUE(LiteViewerWindow::DroppedMarkdownFiles(&image).isEmpty());

  QMimeData text;
  text.setText(QStringLiteral("not a file"));
  EXPECT_TRUE(LiteViewerWindow::DroppedMarkdownFiles(&text).isEmpty());
  EXPECT_TRUE(LiteViewerWindow::DroppedMarkdownFiles(nullptr).isEmpty());
}

TEST(LiteViewerWindow, DropOpensFirstHereAndRestInNewWindows) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString a = WriteFile(dir, QStringLiteral("a.md"), "# A\n");
  const QString b = WriteFile(dir, QStringLiteral("b.md"), "# B\n");
  const QString c = WriteFile(dir, QStringLiteral("c.markdown"), "# C\n");
  const QString png = WriteFile(dir, QStringLiteral("p.png"), "png");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();

  QMimeData mime;
  mime.setUrls({QUrl::fromLocalFile(png), QUrl::fromLocalFile(a),
                QUrl::fromLocalFile(b), QUrl::fromLocalFile(c)});
  QDropEvent drop(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton,
                  Qt::NoModifier);
  ASSERT_TRUE(SendDragEnter(window, &mime));
  ASSERT_TRUE(RunAndWaitForRender(
      window, [&] { QCoreApplication::sendEvent(window, &drop); }));
  EXPECT_EQ(window->view()->current_file(), a);
  // b and c each get a window of their own; the image is skipped.
  EXPECT_EQ(liteviewer.windows().size(), 3);
}

TEST(LiteViewerWindow, ReloadKeepsDocumentAndDoesNotReannounce) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("a.md"), "# Alpha\n");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));

  QSignalSpy opened(window, &LiteViewerWindow::documentOpened);
  ASSERT_TRUE(RunAndWaitForRender(window, [&] { window->Reload(); }));
  EXPECT_EQ(window->view()->current_file(), path);
  EXPECT_EQ(opened.count(), 0);
}

TEST(LiteViewerWindow, LiveReloadPicksUpFileChanges) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("live.md"), "# Before\n");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));
  ASSERT_TRUE(HasHeading(window->view(), QStringLiteral("Before")));

  QSignalSpy reloaded(window->view(), &MarkdownView::documentReloaded);
  ASSERT_FALSE(
      WriteFile(dir, QStringLiteral("live.md"), "# After\n").isEmpty());
  ASSERT_TRUE(reloaded.wait(kRenderTimeoutMs));
  EXPECT_TRUE(HasHeading(window->view(), QStringLiteral("After")));
  EXPECT_TRUE(StatusText(window).contains(QStringLiteral("live.md")));
}

TEST(LiteViewerApp, OpenedFilesAreRememberedAcrossInstances) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("recent.md"), "# R\n");
  {
    LiteViewerApp liteviewer;
    ASSERT_TRUE(OpenAndWait(liteviewer.NewWindow(), path));
    ASSERT_FALSE(liteviewer.recent_files().entries().isEmpty());
    EXPECT_EQ(liteviewer.recent_files().entries().first(), path);
  }
  LiteViewerApp reloaded;
  ASSERT_FALSE(reloaded.recent_files().entries().isEmpty());
  EXPECT_EQ(reloaded.recent_files().entries().first(), path);
}

TEST(LiteViewerApp, MissingRecentFilesAreDroppedOnLoad) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString kept = WriteFile(dir, QStringLiteral("kept.md"), "# K\n");
  {
    QSettings settings;
    settings.setValue(
        QStringLiteral("recent_files"),
        QStringList({dir.filePath(QStringLiteral("gone.md")), kept}));
  }
  LiteViewerApp liteviewer;
  EXPECT_EQ(liteviewer.recent_files().entries(), QStringList({kept}));
  EXPECT_EQ(QSettings().value(QStringLiteral("recent_files")).toStringList(),
            QStringList({kept}));
}
