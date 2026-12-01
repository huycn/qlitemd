#include "liteviewer_settings.h"

#include <QByteArray>
#include <QSettings>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {

QString IniPath(const QTemporaryDir& dir) {
  return dir.filePath(QStringLiteral("qtmdview.ini"));
}

}  // namespace

TEST(LiteViewerSettings, DefaultsWhenEmpty) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const LiteViewerSettings settings(IniPath(dir));
  EXPECT_EQ(settings.theme_mode(), ThemeMode::kAuto);
  EXPECT_EQ(settings.view_options(), ViewOptions());
  EXPECT_DOUBLE_EQ(settings.zoom(), 1.0);
  EXPECT_TRUE(settings.reopen_last_file());
  EXPECT_TRUE(settings.last_document().path.isEmpty());
  EXPECT_EQ(settings.last_document().scroll, 0);
  EXPECT_TRUE(settings.window_geometry().isEmpty());
  EXPECT_TRUE(settings.window_state().isEmpty());
  EXPECT_TRUE(settings.recent_files().isEmpty());
}

TEST(LiteViewerSettings, RoundTripsThroughTheIniFile) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  ViewOptions options;
  options.code_line_numbers = true;
  options.formulas = false;
  options.mermaid = false;
  options.github_admonitions = true;
  options.fonts.text_family = QStringLiteral("Inter");
  options.fonts.text_size_px = 17;
  options.fonts.code_family = QStringLiteral("JetBrains Mono");
  options.fonts.code_size_px = 14;
  LastDocument last;
  last.path = QStringLiteral("/docs/a.md");
  last.scroll = 420;
  {
    LiteViewerSettings settings(IniPath(dir));
    settings.set_theme_mode(ThemeMode::kDark);
    settings.set_view_options(options);
    settings.set_zoom(1.21);
    settings.set_reopen_last_file(false);
    settings.set_last_document(last);
    settings.set_window_layout(QByteArray("geometry\0bytes", 14),
                               QByteArray("state"));
    settings.set_recent_files({QStringLiteral("/docs/a.md")});
    settings.Sync();
  }
  const LiteViewerSettings settings(IniPath(dir));
  EXPECT_EQ(settings.theme_mode(), ThemeMode::kDark);
  EXPECT_EQ(settings.view_options(), options);
  EXPECT_DOUBLE_EQ(settings.zoom(), 1.21);
  EXPECT_FALSE(settings.reopen_last_file());
  EXPECT_EQ(settings.last_document().path, last.path);
  EXPECT_EQ(settings.last_document().scroll, last.scroll);
  EXPECT_EQ(settings.window_geometry(), QByteArray("geometry\0bytes", 14));
  EXPECT_EQ(settings.window_state(), QByteArray("state"));
  EXPECT_EQ(settings.recent_files(),
            QStringList({QStringLiteral("/docs/a.md")}));
}

TEST(LiteViewerSettings, BadValuesFallBackToDefaults) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  {
    QSettings raw(IniPath(dir), QSettings::IniFormat);
    raw.setValue(QStringLiteral("theme_mode"), QStringLiteral("purple"));
    raw.setValue(QStringLiteral("view/code_line_numbers"),
                 QStringLiteral("maybe"));
    raw.setValue(QStringLiteral("view/formulas"), QStringLiteral("nope"));
    raw.setValue(QStringLiteral("view/admonitions"), QStringLiteral("rst"));
    raw.setValue(QStringLiteral("view/zoom"), 99);
    raw.setValue(QStringLiteral("session/reopen_last_file"),
                 QStringLiteral("sometimes"));
    raw.setValue(QStringLiteral("session/last_scroll"), -5);
    raw.setValue(QStringLiteral("fonts/text_size_px"), 900);
    raw.setValue(QStringLiteral("fonts/code_size_px"), QStringLiteral("big"));
  }
  const LiteViewerSettings settings(IniPath(dir));
  EXPECT_EQ(settings.theme_mode(), ThemeMode::kAuto);
  EXPECT_EQ(settings.view_options(), ViewOptions());
  EXPECT_DOUBLE_EQ(settings.zoom(), 1.0);
  EXPECT_TRUE(settings.reopen_last_file());
  EXPECT_EQ(settings.last_document().scroll, 0);
}

// A font left at the theme default is not written, so a later change of
// the theme's fonts reaches users who never picked their own.
TEST(LiteViewerSettings, DefaultFontsAreRemovedNotWritten) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  ViewOptions options;
  options.fonts.text_size_px = 18;
  {
    LiteViewerSettings settings(IniPath(dir));
    settings.set_view_options(options);
    options.fonts = MarkdownFonts();
    settings.set_view_options(options);
    settings.Sync();
  }
  const QSettings raw(IniPath(dir), QSettings::IniFormat);
  EXPECT_FALSE(raw.contains(QStringLiteral("fonts/text_size_px")));
  EXPECT_FALSE(raw.contains(QStringLiteral("fonts/text_family")));
}

// Settings written before this module used these keys; they must still load.
TEST(LiteViewerSettings, KeepsTheOriginalKeyNames) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  {
    QSettings raw(IniPath(dir), QSettings::IniFormat);
    raw.setValue(QStringLiteral("recent_files"),
                 QStringList({QStringLiteral("/old.md")}));
    raw.setValue(QStringLiteral("theme_mode"), QStringLiteral("light"));
  }
  const LiteViewerSettings settings(IniPath(dir));
  EXPECT_EQ(settings.recent_files(), QStringList({QStringLiteral("/old.md")}));
  EXPECT_EQ(settings.theme_mode(), ThemeMode::kLight);
}
