#include "liteviewer_app.h"

#include <functional>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>

#include <gtest/gtest.h>

#include "document_files.h"
#include "find_bar.h"
#include "handoff_message.h"
#include "liteviewer_window.h"
#include "markdown_view.h"
#include "outline_dock.h"
#include "theme_follower.h"

int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  // No session bus: the desktop's portal must not decide theme tests.
  qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/qlitemd-test");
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

// Waits until every window in |windows| shows a rendered document.
bool WaitForDocuments(const QList<LiteViewerWindow*>& windows) {
  const QDeadlineTimer deadline(kRenderTimeoutMs);
  auto all_rendered = [&windows] {
    for (const LiteViewerWindow* window : windows) {
      if (!window->view()->has_document()) {
        return false;
      }
    }
    return true;
  };
  while (!all_rendered() && !deadline.hasExpired()) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
  }
  return all_rendered();
}

void TriggerAction(LiteViewerWindow* window, const QString& object_name) {
  QAction* action = window->findChild<QAction*>(object_name);
  ASSERT_NE(action, nullptr) << object_name.toStdString();
  action->trigger();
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

TEST(LiteViewerApp, HandoffResolvesPathsFromTheSendersDirectory) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString first = WriteFile(dir, QStringLiteral("a.md"), "# Alpha\n");
  const QString second = WriteFile(dir, QStringLiteral("b.md"), "# Beta\n");

  LiteViewerApp liteviewer;
  liteviewer.OpenPaths({});
  HandoffMessage message;
  message.cwd = dir.path();
  message.files =
      QStringList({QStringLiteral("a.md"), QStringLiteral("sub/../b.md")});
  const QList<LiteViewerWindow*> opened = liteviewer.OpenHandoff(message);
  ASSERT_EQ(opened.size(), 2);
  EXPECT_EQ(liteviewer.windows().size(), 3);
  ASSERT_TRUE(WaitForDocuments(opened));
  EXPECT_EQ(opened[0]->view()->current_file(), first);
  EXPECT_EQ(opened[1]->view()->current_file(), second);
}

TEST(LiteViewerApp, HandoffWithoutFilesOpensWelcomeWindow) {
  LiteViewerApp liteviewer;
  liteviewer.OpenPaths({});
  HandoffMessage message;
  message.cwd = QDir::currentPath();
  const QList<LiteViewerWindow*> opened = liteviewer.OpenHandoff(message);
  ASSERT_EQ(opened.size(), 1);
  EXPECT_FALSE(opened.first()->view()->has_document());
  EXPECT_EQ(liteviewer.windows().size(), 2);
}

TEST(LiteViewerWindow, NewWindowActionOpensEmptyWindow) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("a.md"), "# Alpha\n");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));

  TriggerAction(window, QStringLiteral("liteviewer_new_window_action"));
  const QList<LiteViewerWindow*> windows = liteviewer.windows();
  ASSERT_EQ(windows.size(), 2);
  EXPECT_EQ(windows.first(), window);
  EXPECT_EQ(window->view()->current_file(), path);
  EXPECT_FALSE(windows.last()->view()->has_document());
  EXPECT_TRUE(windows.last()->isVisible());
}

TEST(LiteViewerWindow, CloseWindowActionClosesOnlyThatWindow) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* first = liteviewer.NewWindow();
  LiteViewerWindow* second = liteviewer.NewWindow();

  TriggerAction(second, QStringLiteral("liteviewer_close_window_action"));
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  EXPECT_EQ(liteviewer.windows(), QList<LiteViewerWindow*>({first}));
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

namespace {

// Theme tests save the mode; start and end each one from Auto.
class ThemeTest : public ::testing::Test {
 protected:
  void SetUp() override { QSettings().remove(QStringLiteral("theme_mode")); }
  void TearDown() override { QSettings().remove(QStringLiteral("theme_mode")); }
};

// Lightness of the page background, sampled near the view's top-left
// corner, where the placeholder text never reaches.
int BackgroundLightness(LiteViewerWindow* window) {
  const QImage image = window->view()->grab().toImage();
  return image.isNull() ? -1 : image.pixelColor(4, 4).lightness();
}

}  // namespace

TEST_F(ThemeTest, ModeAppliesToEveryWindowAndToNewOnes) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* first = liteviewer.NewWindow();
  ASSERT_EQ(liteviewer.theme_mode(), ThemeMode::kAuto);

  liteviewer.SetThemeMode(ThemeMode::kDark);
  EXPECT_EQ(first->view()->theme(), MarkdownTheme::Dark);
  LiteViewerWindow* second = liteviewer.NewWindow();
  EXPECT_EQ(second->view()->theme(), MarkdownTheme::Dark);
  for (LiteViewerWindow* window : {first, second}) {
    const QAction* dark = window->findChild<QAction*>(
        QStringLiteral("liteviewer_theme_dark_action"));
    ASSERT_NE(dark, nullptr);
    EXPECT_TRUE(dark->isChecked());
  }

  liteviewer.SetThemeMode(ThemeMode::kLight);
  EXPECT_EQ(first->view()->theme(), MarkdownTheme::Light);
  EXPECT_EQ(second->view()->theme(), MarkdownTheme::Light);
}

TEST_F(ThemeTest, MenuInOneWindowSwitchesAll) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* first = liteviewer.NewWindow();
  LiteViewerWindow* second = liteviewer.NewWindow();

  TriggerAction(first, QStringLiteral("liteviewer_theme_dark_action"));
  EXPECT_EQ(liteviewer.theme_mode(), ThemeMode::kDark);
  EXPECT_EQ(second->view()->theme(), MarkdownTheme::Dark);
  EXPECT_TRUE(
      second
          ->findChild<QAction*>(QStringLiteral("liteviewer_theme_dark_action"))
          ->isChecked());
}

TEST_F(ThemeTest, ChosenModeIsSavedButOneRunOverrideIsNot) {
  {
    LiteViewerApp liteviewer;
    liteviewer.SetThemeMode(ThemeMode::kDark);
  }
  {
    LiteViewerApp liteviewer;
    EXPECT_EQ(liteviewer.theme_mode(), ThemeMode::kDark);
    liteviewer.SetThemeMode(ThemeMode::kLight, /*remember=*/false);
    EXPECT_EQ(liteviewer.theme_mode(), ThemeMode::kLight);
  }
  LiteViewerApp liteviewer;
  EXPECT_EQ(liteviewer.theme_mode(), ThemeMode::kDark);
}

TEST_F(ThemeTest, UnknownSavedModeMeansAuto) {
  QSettings().setValue(QStringLiteral("theme_mode"), QStringLiteral("purple"));
  LiteViewerApp liteviewer;
  EXPECT_EQ(liteviewer.theme_mode(), ThemeMode::kAuto);
}

// The view re-renders documents on a theme change but not its placeholder
// page; the window redraws that itself.
TEST_F(ThemeTest, WelcomePageFollowsTheTheme) {
  LiteViewerApp liteviewer;
  liteviewer.SetThemeMode(ThemeMode::kLight);
  LiteViewerWindow* window = liteviewer.OpenPaths({}).first();
  const int light = BackgroundLightness(window);
  ASSERT_GT(light, 128);

  liteviewer.SetThemeMode(ThemeMode::kDark);
  EXPECT_FALSE(window->view()->has_document());
  EXPECT_LT(BackgroundLightness(window), 128);
}

TEST_F(ThemeTest, DocumentFollowsTheTheme) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("a.md"), "# Alpha\n");
  LiteViewerApp liteviewer;
  liteviewer.SetThemeMode(ThemeMode::kLight);
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));
  ASSERT_GT(BackgroundLightness(window), 128);

  ASSERT_TRUE(RunAndWaitForRender(
      window, [&] { liteviewer.SetThemeMode(ThemeMode::kDark); }));
  EXPECT_LT(BackgroundLightness(window), 128);
}

namespace {

// Three "apple"s (one capitalized) under nested headings, and enough text
// before the last heading that jumping to it has to scroll.
QByteArray ReadingDocument() {
  QByteArray text =
      "# Alpha\n\napple one\n\n## Beta\n\nApple two\n\n### Gamma\n\n"
      "apple three\n\n";
  for (int i = 0; i < 120; ++i) {
    text += "Filler paragraph " + QByteArray::number(i) + ".\n\n";
  }
  text += "## Delta\n\nThe end.\n";
  return text;
}

LiteViewerWindow* OpenReadingDocument(LiteViewerApp* liteviewer,
                                      const QTemporaryDir& dir) {
  const QString path =
      WriteFile(dir, QStringLiteral("reading.md"), ReadingDocument());
  LiteViewerWindow* window = liteviewer->NewWindow();
  return OpenAndWait(window, path) ? window : nullptr;
}

QLineEdit* FindEdit(LiteViewerWindow* window) {
  return window->findChild<QLineEdit*>(QStringLiteral("liteviewer_find_edit"));
}

}  // namespace

TEST(FindBar, StatusText) {
  EXPECT_EQ(FindStatusText(true, 2, 12, false, false),
            QStringLiteral("3 of 12"));
  EXPECT_EQ(FindStatusText(true, 0, 3, true, false),
            QStringLiteral("1 of 3, continued from the top"));
  EXPECT_EQ(FindStatusText(true, 2, 3, true, true),
            QStringLiteral("3 of 3, continued from the bottom"));
  EXPECT_EQ(FindStatusText(false, -1, 0, false, false),
            QStringLiteral("No results"));
}

TEST(FindBar, SearchesAsYouTypeAndStepsThroughMatches) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = OpenReadingDocument(&liteviewer, dir);
  ASSERT_NE(window, nullptr);
  FindBar* bar = window->find_bar();
  EXPECT_FALSE(bar->isVisible());

  TriggerAction(window, QStringLiteral("liteviewer_find_action"));
  EXPECT_TRUE(bar->isVisible());
  QTest::keyClicks(FindEdit(window), QStringLiteral("apple"));
  EXPECT_EQ(bar->status_text(), QStringLiteral("1 of 3"));

  QTest::keyClick(FindEdit(window), Qt::Key_Return);
  EXPECT_EQ(bar->status_text(), QStringLiteral("2 of 3"));
  TriggerAction(window, QStringLiteral("liteviewer_find_next_action"));
  EXPECT_EQ(bar->status_text(), QStringLiteral("3 of 3"));
  TriggerAction(window, QStringLiteral("liteviewer_find_next_action"));
  EXPECT_EQ(bar->status_text(),
            QStringLiteral("1 of 3, continued from the top"));
  QTest::keyClick(FindEdit(window), Qt::Key_Return, Qt::ShiftModifier);
  EXPECT_EQ(bar->status_text(),
            QStringLiteral("3 of 3, continued from the bottom"));
  TriggerAction(window, QStringLiteral("liteviewer_find_previous_action"));
  EXPECT_EQ(bar->status_text(), QStringLiteral("2 of 3"));
}

TEST(FindBar, MatchCaseAndNoResults) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = OpenReadingDocument(&liteviewer, dir);
  ASSERT_NE(window, nullptr);
  FindBar* bar = window->find_bar();
  bar->Open();
  QTest::keyClicks(FindEdit(window), QStringLiteral("apple"));
  EXPECT_TRUE(bar->status_text().endsWith(QStringLiteral("of 3")));

  window->findChild<QCheckBox*>(QStringLiteral("liteviewer_find_case"))
      ->setChecked(true);
  EXPECT_TRUE(bar->status_text().endsWith(QStringLiteral("of 2")))
      << bar->status_text().toStdString();

  QTest::keyClicks(FindEdit(window), QStringLiteral("zzz"));
  EXPECT_EQ(bar->status_text(), QStringLiteral("No results"));

  FindEdit(window)->clear();
  QTest::keyClicks(FindEdit(window), QStringLiteral("a"));
  QTest::keyClick(FindEdit(window), Qt::Key_Backspace);
  EXPECT_TRUE(bar->status_text().isEmpty());
}

TEST(FindBar, NextWithEmptyFieldOpensTheBarAndCloseHidesIt) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  FindBar* bar = window->find_bar();
  TriggerAction(window, QStringLiteral("liteviewer_find_next_action"));
  EXPECT_TRUE(bar->isVisible());
  window->findChild<QPushButton*>(QStringLiteral("liteviewer_find_close"))
      ->click();
  EXPECT_FALSE(bar->isVisible());
}

TEST(FindBar, NewRenderClearsTheStatus) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = OpenReadingDocument(&liteviewer, dir);
  ASSERT_NE(window, nullptr);
  window->find_bar()->Open();
  QTest::keyClicks(FindEdit(window), QStringLiteral("apple"));
  ASSERT_FALSE(window->find_bar()->status_text().isEmpty());
  const QString other = WriteFile(dir, QStringLiteral("other.md"), "# Other\n");
  ASSERT_TRUE(OpenAndWait(window, other));
  EXPECT_TRUE(window->find_bar()->status_text().isEmpty());
}

TEST(OutlineDock, TreeFollowsHeadingLevels) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = OpenReadingDocument(&liteviewer, dir);
  ASSERT_NE(window, nullptr);
  QTreeWidget* tree = window->outline_dock()->tree();
  ASSERT_EQ(tree->topLevelItemCount(), 1);
  QTreeWidgetItem* alpha = tree->topLevelItem(0);
  EXPECT_EQ(alpha->text(0), QStringLiteral("Alpha"));
  ASSERT_EQ(alpha->childCount(), 2);
  EXPECT_EQ(alpha->child(0)->text(0), QStringLiteral("Beta"));
  ASSERT_EQ(alpha->child(0)->childCount(), 1);
  EXPECT_EQ(alpha->child(0)->child(0)->text(0), QStringLiteral("Gamma"));
  EXPECT_EQ(alpha->child(1)->text(0), QStringLiteral("Delta"));

  // A new document replaces the tree.
  const QString flat =
      WriteFile(dir, QStringLiteral("flat.md"), "## One\n\n## Two\n");
  ASSERT_TRUE(OpenAndWait(window, flat));
  EXPECT_EQ(tree->topLevelItemCount(), 2);
}

TEST(OutlineDock, ClickingAHeadingScrollsToIt) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = OpenReadingDocument(&liteviewer, dir);
  ASSERT_NE(window, nullptr);
  TriggerAction(window, QStringLiteral("liteviewer_outline_action"));
  EXPECT_TRUE(window->outline_dock()->isVisible());
  ASSERT_EQ(window->view()->ScrollPosition(), 0);

  QTreeWidget* tree = window->outline_dock()->tree();
  QTreeWidgetItem* delta = tree->topLevelItem(0)->child(1);
  emit tree->itemClicked(delta, 0);
  EXPECT_GT(window->view()->ScrollPosition(), 0);

  TriggerAction(window, QStringLiteral("liteviewer_outline_action"));
  EXPECT_FALSE(window->outline_dock()->isVisible());
}

TEST(LiteViewerWindow, ZoomActionsUpdateTheStatusBar) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  const QLabel* label =
      window->findChild<QLabel*>(QStringLiteral("liteviewer_zoom_label"));
  ASSERT_NE(label, nullptr);
  EXPECT_EQ(label->text(), QStringLiteral("100%"));

  TriggerAction(window, QStringLiteral("liteviewer_zoom_in_action"));
  EXPECT_GT(window->view()->zoom(), 1.0);
  EXPECT_EQ(label->text(), QStringLiteral("110%"));
  TriggerAction(window, QStringLiteral("liteviewer_zoom_out_action"));
  TriggerAction(window, QStringLiteral("liteviewer_zoom_out_action"));
  EXPECT_LT(window->view()->zoom(), 1.0);
  TriggerAction(window, QStringLiteral("liteviewer_zoom_reset_action"));
  EXPECT_EQ(label->text(), QStringLiteral("100%"));
}

// The zoom keys belong to MarkdownView; the menu only shows them. A second
// owner for the same keys would make both ambiguous.
TEST(LiteViewerWindow, ZoomMenuItemsDoNotClaimTheZoomKeys) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  for (const char* name :
       {"liteviewer_zoom_in_action", "liteviewer_zoom_out_action",
        "liteviewer_zoom_reset_action"}) {
    const QAction* action =
        window->findChild<QAction*>(QString::fromLatin1(name));
    ASSERT_NE(action, nullptr) << name;
    EXPECT_TRUE(action->shortcut().isEmpty()) << name;
    EXPECT_TRUE(action->text().contains(QLatin1Char('\t'))) << name;
  }
}

TEST(FindBar, EscapeClosesTheBar) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  window->activateWindow();
  ASSERT_TRUE(QTest::qWaitForWindowActive(window));
  window->find_bar()->Open();
  ASSERT_TRUE(window->find_bar()->isVisible());
  QTest::keyClick(FindEdit(window), Qt::Key_Escape);
  EXPECT_FALSE(window->find_bar()->isVisible());
}
