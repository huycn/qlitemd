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
#include <QFontComboBox>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMimeData>
#include <QPrinter>
#include <QPushButton>
#include <QSettings>
#include <QSignalSpy>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QUrl>

#include <gtest/gtest.h>

#include "document_files.h"
#include "find_bar.h"
#include "fonts_dialog.h"
#include "handoff_message.h"
#include "liteviewer_window.h"
#include "markdown_fonts.h"
#include "markdown_view.h"
#include "outline_dock.h"
#include "svg_icons.h"
#include "theme_follower.h"

// Every test starts from empty settings: zoom, layout, view options and the
// last document would otherwise leak from one test into the next.
class ClearSettingsListener : public ::testing::EmptyTestEventListener {
  void OnTestStart(const ::testing::TestInfo&) override {
    QSettings settings;
    settings.clear();
    settings.sync();
  }
};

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
  ::testing::UnitTest::GetInstance()->listeners().Append(
      new ClearSettingsListener);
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
  EXPECT_EQ(opened.first()->windowTitle(), QStringLiteral("qtmdview"));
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
  EXPECT_EQ(window->windowTitle(), QStringLiteral("notes.md - qtmdview"));
}

TEST(LiteViewerApp, MissingFileKeepsDefaultTitle) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  EXPECT_FALSE(window->OpenFile(dir.filePath(QStringLiteral("missing.md"))));
  EXPECT_FALSE(window->view()->has_document());
  EXPECT_EQ(window->windowTitle(), QStringLiteral("qtmdview"));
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
  EXPECT_EQ(window->windowTitle(), QStringLiteral("a.md - qtmdview"));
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

TEST(Settings, ViewOptionsApplyToEveryWindowAndAreSaved) {
  {
    LiteViewerApp liteviewer;
    LiteViewerWindow* first = liteviewer.NewWindow();
    LiteViewerWindow* second = liteviewer.NewWindow();
    TriggerAction(first, QStringLiteral("liteviewer_line_numbers_action"));
    TriggerAction(first, QStringLiteral("liteviewer_mermaid_action"));
    EXPECT_TRUE(second->view()->code_line_numbers());
    EXPECT_FALSE(second->view()->mermaid_rendering_enabled());
    EXPECT_TRUE(second->view_options().code_line_numbers);
  }
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  EXPECT_TRUE(window->view()->code_line_numbers());
  EXPECT_FALSE(window->view()->mermaid_rendering_enabled());
  EXPECT_TRUE(window->view()->formula_rendering_enabled());
  EXPECT_EQ(window->view()->admonition_mode(), MarkdownAdmonitionMode::kMpe);
  TriggerAction(window, QStringLiteral("liteviewer_github_admonitions_action"));
  EXPECT_EQ(window->view()->admonition_mode(), MarkdownAdmonitionMode::kGithub);
}

namespace {

// Opens View > Fonts in |window| and runs |drive| on the modal dialog from
// inside its event loop; |drive| must close the dialog.
void WithFontsDialog(LiteViewerWindow* window,
                     const std::function<void(FontsDialog*)>& drive) {
  bool driven = false;
  QTimer::singleShot(0, window, [&] {
    auto* dialog =
        qobject_cast<FontsDialog*>(QApplication::activeModalWidget());
    ASSERT_NE(dialog, nullptr);
    driven = true;
    drive(dialog);
  });
  TriggerAction(window, QStringLiteral("liteviewer_fonts_action"));
  EXPECT_TRUE(driven);
}

}  // namespace

TEST(Settings, FontsDialogPreviewsEverywhereAndCancelRestores) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* first = liteviewer.NewWindow();
  LiteViewerWindow* second = liteviewer.NewWindow();
  WithFontsDialog(first, [&](FontsDialog* dialog) {
    dialog->text_size_box()->setValue(21);
    // Previewed in every window while the dialog is still open.
    EXPECT_EQ(second->view()->document_fonts().text_size_px, 21);
    // Untouched fields stay at the default.
    EXPECT_TRUE(dialog->fonts().text_family.isEmpty());
    EXPECT_EQ(dialog->fonts().code_size_px, 0);
    dialog->reject();
  });
  EXPECT_EQ(first->view()->document_fonts().text_size_px,
            kLiteViewerTextSizePx);
  EXPECT_EQ(second->view()->document_fonts().text_size_px,
            kLiteViewerTextSizePx);
  EXPECT_EQ(liteviewer.view_options().fonts, MarkdownFonts());
}

// The row labels are mnemonics for the font boxes, not literal '&' text.
TEST(Settings, FontsDialogLabelsHaveBuddies) {
  FontsDialog dialog{MarkdownFonts(), MarkdownFonts()};
  for (const auto& [name, buddy] :
       {std::make_pair(QStringLiteral("liteviewer_text_font_label"),
                       static_cast<QWidget*>(dialog.text_family_box())),
        std::make_pair(QStringLiteral("liteviewer_code_font_label"),
                       static_cast<QWidget*>(dialog.code_family_box()))}) {
    auto* label = dialog.findChild<QLabel*>(name);
    ASSERT_NE(label, nullptr) << name.toStdString();
    EXPECT_EQ(label->buddy(), buddy) << name.toStdString();
  }
}

TEST(Settings, FontsDialogOkIsSavedAndRestoreDefaultsClears) {
  {
    LiteViewerApp liteviewer;
    LiteViewerWindow* window = liteviewer.NewWindow();
    WithFontsDialog(window, [](FontsDialog* dialog) {
      dialog->code_size_box()->setValue(16);
      dialog->accept();
    });
    EXPECT_EQ(window->view()->document_fonts().code_size_px, 16);
  }
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  EXPECT_EQ(window->view()->document_fonts().code_size_px, 16);
  WithFontsDialog(window, [](FontsDialog* dialog) {
    EXPECT_EQ(dialog->code_size_box()->value(), 16);
    // An unset text size shows qtmdview's default, not the library's.
    EXPECT_EQ(dialog->text_size_box()->value(), kLiteViewerTextSizePx);
    dialog->ResetToDefaults();
    EXPECT_EQ(dialog->code_size_box()->value(), kMarkdownDefaultCodeSizePx);
    dialog->accept();
  });
  EXPECT_EQ(window->view()->document_fonts(),
            LiteViewerDocumentFonts(MarkdownFonts()));
  EXPECT_EQ(liteviewer.view_options().fonts, MarkdownFonts());
}

TEST(Settings, LastZoomIsUsedByNewWindows) {
  {
    LiteViewerApp liteviewer;
    LiteViewerWindow* window = liteviewer.NewWindow();
    TriggerAction(window, QStringLiteral("liteviewer_zoom_in_action"));
    EXPECT_GT(liteviewer.NewWindow()->view()->zoom(), 1.0);
  }
  LiteViewerApp liteviewer;
  EXPECT_GT(liteviewer.NewWindow()->view()->zoom(), 1.0);
}

TEST(Settings, ReopensTheLastDocumentAtItsScrollPosition) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  int scroll = 0;
  QString path;
  {
    LiteViewerApp liteviewer;
    LiteViewerWindow* window = OpenReadingDocument(&liteviewer, dir);
    ASSERT_NE(window, nullptr);
    path = window->view()->current_file();
    window->view()->SetScrollPosition(300);
    scroll = window->view()->ScrollPosition();
    ASSERT_GT(scroll, 0);
    window->close();
  }
  LiteViewerApp liteviewer;
  const QList<LiteViewerWindow*> opened = liteviewer.OpenStartup({});
  ASSERT_EQ(opened.size(), 1);
  ASSERT_TRUE(WaitForDocuments(opened));
  EXPECT_EQ(opened.first()->view()->current_file(), path);
  EXPECT_EQ(opened.first()->view()->ScrollPosition(), scroll);
}

TEST(Settings, StartupShowsWelcomeWhenReopenIsOffOrTheFileIsGone) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("a.md"), "# A\n");
  {
    LiteViewerApp liteviewer;
    LiteViewerWindow* window = liteviewer.NewWindow();
    ASSERT_TRUE(OpenAndWait(window, path));
    TriggerAction(window, QStringLiteral("liteviewer_reopen_action"));
    window->close();
  }
  {
    LiteViewerApp liteviewer;
    const QList<LiteViewerWindow*> opened = liteviewer.OpenStartup({});
    ASSERT_EQ(opened.size(), 1);
    EXPECT_TRUE(opened.first()->view()->pending_file().isEmpty());
    EXPECT_FALSE(opened.first()->view()->has_document());
    // Turn it back on; the file then decides.
    TriggerAction(opened.first(), QStringLiteral("liteviewer_reopen_action"));
  }
  QFile::remove(path);
  LiteViewerApp liteviewer;
  const QList<LiteViewerWindow*> opened = liteviewer.OpenStartup({});
  ASSERT_EQ(opened.size(), 1);
  EXPECT_TRUE(opened.first()->view()->pending_file().isEmpty());
}

TEST(Settings, StartupWithPathsIgnoresTheLastDocument) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString last = WriteFile(dir, QStringLiteral("last.md"), "# L\n");
  const QString given = WriteFile(dir, QStringLiteral("given.md"), "# G\n");
  {
    LiteViewerApp liteviewer;
    LiteViewerWindow* window = liteviewer.NewWindow();
    ASSERT_TRUE(OpenAndWait(window, last));
    window->close();
  }
  LiteViewerApp liteviewer;
  const QList<LiteViewerWindow*> opened = liteviewer.OpenStartup({given});
  ASSERT_EQ(opened.size(), 1);
  ASSERT_TRUE(WaitForDocuments(opened));
  EXPECT_EQ(opened.first()->view()->current_file(), given);
}

TEST(Settings, LayoutOfTheLastArrangedWindowIsRestored) {
  {
    LiteViewerApp liteviewer;
    LiteViewerWindow* window = liteviewer.NewWindow();
    window->resize(640, 480);
    TriggerAction(window, QStringLiteral("liteviewer_outline_action"));
    ASSERT_TRUE(window->outline_dock()->isVisible());
    // Closing hides the dock; that must not be saved as "outline hidden".
    window->close();
  }
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  EXPECT_EQ(window->size(), QSize(640, 480));
  EXPECT_TRUE(window->outline_dock()->isVisible());
}

TEST(Output, ExportHtmlWritesTheDocument) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = OpenReadingDocument(&liteviewer, dir);
  ASSERT_NE(window, nullptr);
  const QString target = dir.filePath(QStringLiteral("out/reading.html"));
  QDir().mkpath(dir.filePath(QStringLiteral("out")));
  ASSERT_TRUE(window->ExportHtmlTo(target));
  QFile html(target);
  ASSERT_TRUE(html.open(QIODevice::ReadOnly));
  const QByteArray content = html.readAll();
  EXPECT_TRUE(content.contains("Delta"));
  EXPECT_TRUE(StatusText(window).contains(QStringLiteral("Exported")));
}

TEST(Output, PrintToPdfAndDisabledWithoutADocument) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* empty = liteviewer.NewWindow();
  EXPECT_FALSE(
      empty->findChild<QAction*>(QStringLiteral("liteviewer_print_action"))
          ->isEnabled());
  EXPECT_FALSE(
      empty->findChild<QAction*>(QStringLiteral("liteviewer_export_action"))
          ->isEnabled());
  QPrinter unused;
  EXPECT_FALSE(empty->PrintTo(&unused));
  EXPECT_FALSE(empty->ExportHtmlTo(dir.filePath(QStringLiteral("x.html"))));

  LiteViewerWindow* window = OpenReadingDocument(&liteviewer, dir);
  ASSERT_NE(window, nullptr);
  EXPECT_TRUE(
      window->findChild<QAction*>(QStringLiteral("liteviewer_print_action"))
          ->isEnabled());
  QPrinter printer(QPrinter::HighResolution);
  printer.setOutputFormat(QPrinter::PdfFormat);
  const QString pdf = dir.filePath(QStringLiteral("reading.pdf"));
  printer.setOutputFileName(pdf);
  ASSERT_TRUE(window->PrintTo(&printer));
  QFile file(pdf);
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  EXPECT_TRUE(file.read(4) == "%PDF");
  EXPECT_GT(file.size(), 1000);
}

TEST(Settings, LastDocumentIsSavedWhenOpenedNotOnlyOnClose) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("a.md"), "# A\n");
  LiteViewerApp liteviewer;
  ASSERT_TRUE(OpenAndWait(liteviewer.NewWindow(), path));
  EXPECT_EQ(liteviewer.settings().last_document().path, path);
}

TEST(History, BackAndForwardAcrossFiles) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString first = WriteFile(dir, QStringLiteral("a.md"), "# Alpha\n");
  const QString second =
      WriteFile(dir, QStringLiteral("b.md"), "# Beta\n\n## Details\n");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, first));
  const QAction* back =
      window->findChild<QAction*>(QStringLiteral("liteviewer_back_action"));
  const QAction* forward =
      window->findChild<QAction*>(QStringLiteral("liteviewer_forward_action"));
  ASSERT_NE(back, nullptr);
  ASSERT_NE(forward, nullptr);
  // Opening the first document is not a navigation away from anything.
  EXPECT_FALSE(back->isEnabled());
  EXPECT_FALSE(forward->isEnabled());

  ASSERT_TRUE(RunAndWaitForRender(
      window, [&] { window->OpenLink(QUrl::fromLocalFile(second)); }));
  EXPECT_TRUE(back->isEnabled());

  ASSERT_TRUE(RunAndWaitForRender(window, [&] {
    TriggerAction(window, QStringLiteral("liteviewer_back_action"));
  }));
  EXPECT_EQ(window->view()->current_file(), first);
  EXPECT_FALSE(back->isEnabled());
  EXPECT_TRUE(forward->isEnabled());

  ASSERT_TRUE(RunAndWaitForRender(window, [&] {
    TriggerAction(window, QStringLiteral("liteviewer_forward_action"));
  }));
  EXPECT_EQ(window->view()->current_file(), second);
  EXPECT_TRUE(back->isEnabled());
  EXPECT_FALSE(forward->isEnabled());
}

TEST(History, OutlineJumpsCanBeUndone) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = OpenReadingDocument(&liteviewer, dir);
  ASSERT_NE(window, nullptr);
  QTreeWidget* tree = window->outline_dock()->tree();
  emit tree->itemClicked(tree->topLevelItem(0)->child(1), 0);
  const int at_delta = window->view()->ScrollPosition();
  ASSERT_GT(at_delta, 0);

  window->GoBack();
  EXPECT_EQ(window->view()->ScrollPosition(), 0);
  window->GoForward();
  EXPECT_EQ(window->view()->ScrollPosition(), at_delta);
}

TEST(History, FailedOpenIsNotANavigation) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = WriteFile(dir, QStringLiteral("a.md"), "# A\n");
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));
  EXPECT_FALSE(
      window->NavigateToFile(dir.filePath(QStringLiteral("missing.md"))));
  EXPECT_FALSE(window->history().CanGoBack());
}

TEST(Polish, ToolbarActionsHaveIconsAndTintFollowsThePalette) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  const QToolBar* bar =
      window->findChild<QToolBar*>(QStringLiteral("liteviewer_tool_bar"));
  ASSERT_NE(bar, nullptr);
  EXPECT_TRUE(bar->isVisible());
  int with_icons = 0;
  for (const QAction* action : bar->actions()) {
    if (action->isSeparator()) {
      continue;
    }
    EXPECT_FALSE(action->icon().isNull()) << action->objectName().toStdString();
    ++with_icons;
  }
  EXPECT_EQ(with_icons, 7);

  EXPECT_EQ(
      TintSvg("<path stroke=\"currentColor\"/>", QColor(0x12, 0x34, 0x56)),
      QByteArray("<path stroke=\"#123456\"/>"));
  EXPECT_FALSE(AppIcon().isNull());
  EXPECT_FALSE(AppIcon().pixmap(256, 256).isNull());
}

TEST(Polish, EveryWidgetAndActionHasAnObjectName) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  for (const QWidget* widget : window->findChildren<QWidget*>()) {
    // Qt's own internals (menu bar extension, dock title buttons, line edit
    // clear button, layouts) are not ours to name; ours are prefixed.
    if (widget->objectName().startsWith(QLatin1String("qt_")) ||
        widget->parentWidget() == nullptr) {
      continue;
    }
    const QString cls = QString::fromLatin1(widget->metaObject()->className());
    // The menu bar's overflow popup is an untitled QMenu Qt creates itself.
    if (cls == QLatin1String("QMenu") && widget->windowTitle().isEmpty()) {
      continue;
    }
    if (cls.startsWith(QLatin1String("Find")) ||
        cls.startsWith(QLatin1String("Outline")) ||
        cls.startsWith(QLatin1String("LiteViewer")) ||
        cls == QLatin1String("MarkdownView") ||
        cls == QLatin1String("QToolBar") || cls == QLatin1String("QMenu")) {
      EXPECT_FALSE(widget->objectName().isEmpty())
          << cls.toStdString()
          << " parent=" << widget->parentWidget()->metaObject()->className()
          << " title=" << widget->windowTitle().toStdString();
    }
  }
}

TEST(Polish, ThePageHasKeyboardFocusWhenTheWindowOpens) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  window->activateWindow();
  ASSERT_TRUE(QTest::qWaitForWindowActive(window));
  QWidget* focused = QApplication::focusWidget();
  ASSERT_NE(focused, nullptr);
  EXPECT_TRUE(window->view()->isAncestorOf(focused));
}

TEST(Polish, HelpMenuHasAbout) {
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  EXPECT_NE(
      window->findChild<QAction*>(QStringLiteral("liteviewer_about_action")),
      nullptr);
  EXPECT_NE(
      window->findChild<QAction*>(QStringLiteral("liteviewer_about_qt_action")),
      nullptr);
}

// qtmdview's default text size is smaller than the library's, so the same
// document lays out shorter than in a bare MarkdownView.
TEST(Polish, BodyTextIsSmallerThanTheLibraryDefault) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  QByteArray text;
  for (int i = 0; i < 60; ++i) {
    text +=
        "A paragraph of ordinary body text that wraps over a line or two "
        "at this width, number " +
        QByteArray::number(i) + ".\n\n";
  }
  const QString path = WriteFile(dir, QStringLiteral("body.md"), text);
  LiteViewerApp liteviewer;
  LiteViewerWindow* window = liteviewer.NewWindow();
  ASSERT_TRUE(OpenAndWait(window, path));

  MarkdownView plain;
  plain.resize(window->view()->size());
  plain.show();
  QSignalSpy finished(&plain, &MarkdownView::renderFinished);
  ASSERT_TRUE(plain.LoadFile(path));
  ASSERT_TRUE(!finished.isEmpty() || finished.wait(kRenderTimeoutMs));

  EXPECT_LT(window->view()->DocumentHeight(), plain.DocumentHeight());
}
