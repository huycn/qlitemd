#include "liteviewer_app.h"

#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "liteviewer_window.h"
#include "markdown_view.h"

int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

namespace {

QString WriteFile(const QTemporaryDir& dir, const QString& name,
                  const QByteArray& content) {
  const QString path = dir.filePath(name);
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly)) {
    return {};
  }
  file.write(content);
  return path;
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
  QSignalSpy finished(window->view(), &MarkdownView::renderFinished);
  ASSERT_TRUE(window->OpenFile(path));
  // A cache hit may commit synchronously, before the spy can wait.
  if (finished.isEmpty()) {
    ASSERT_TRUE(finished.wait(30000));
  }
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
