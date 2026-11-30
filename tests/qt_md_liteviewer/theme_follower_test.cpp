#include "theme_follower.h"

#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>
#include <QtGlobal>

#include <gtest/gtest.h>

// Runs inside test_liteviewer_app, whose main() creates the QApplication.

TEST(ThemeMode, ParseAcceptsTheThreeNamesInAnyCase) {
  ThemeMode mode = ThemeMode::kAuto;
  EXPECT_TRUE(ParseThemeMode(QStringLiteral("dark"), &mode));
  EXPECT_EQ(mode, ThemeMode::kDark);
  EXPECT_TRUE(ParseThemeMode(QStringLiteral(" Light "), &mode));
  EXPECT_EQ(mode, ThemeMode::kLight);
  EXPECT_TRUE(ParseThemeMode(QStringLiteral("AUTO"), &mode));
  EXPECT_EQ(mode, ThemeMode::kAuto);
}

TEST(ThemeMode, ParseRejectsOtherTextAndKeepsTheValue) {
  ThemeMode mode = ThemeMode::kDark;
  EXPECT_FALSE(ParseThemeMode(QStringLiteral("system"), &mode));
  EXPECT_FALSE(ParseThemeMode(QString(), &mode));
  EXPECT_EQ(mode, ThemeMode::kDark);
}

TEST(ThemeMode, NamesRoundTrip) {
  for (ThemeMode mode :
       {ThemeMode::kAuto, ThemeMode::kLight, ThemeMode::kDark}) {
    ThemeMode parsed = ThemeMode::kAuto;
    ASSERT_TRUE(ParseThemeMode(ThemeModeName(mode), &parsed));
    EXPECT_EQ(parsed, mode);
  }
}

TEST(ThemeMode, ResolveFollowsTheSystemOnlyInAuto) {
  EXPECT_EQ(ResolveTheme(ThemeMode::kAuto, false), MarkdownTheme::Light);
  EXPECT_EQ(ResolveTheme(ThemeMode::kAuto, true), MarkdownTheme::Dark);
  EXPECT_EQ(ResolveTheme(ThemeMode::kLight, true), MarkdownTheme::Light);
  EXPECT_EQ(ResolveTheme(ThemeMode::kLight, false), MarkdownTheme::Light);
  EXPECT_EQ(ResolveTheme(ThemeMode::kDark, false), MarkdownTheme::Dark);
  EXPECT_EQ(ResolveTheme(ThemeMode::kDark, true), MarkdownTheme::Dark);
}

TEST(ThemeMode, PaletteLightnessDecidesDark) {
  EXPECT_TRUE(IsDarkPalette(QPalette(QColor(0x20, 0x20, 0x20))));
  EXPECT_FALSE(IsDarkPalette(QPalette(QColor(0xf0, 0xf0, 0xf0))));
}

TEST(ThemeMode, PortalValuesMapToPreferences) {
  EXPECT_EQ(PortalColorPreference(0), ColorPreference::kUnknown);
  EXPECT_EQ(PortalColorPreference(1), ColorPreference::kDark);
  EXPECT_EQ(PortalColorPreference(2), ColorPreference::kLight);
  EXPECT_EQ(PortalColorPreference(7), ColorPreference::kUnknown);
}

TEST(ThemeMode, FirstKnownSourceWins) {
  using P = ColorPreference;
  // The portal beats Qt's platform theme (KDE without a scheme says Light).
  EXPECT_TRUE(CombineSystemDark(P::kDark, P::kLight, false));
  EXPECT_FALSE(CombineSystemDark(P::kLight, P::kDark, true));
  // No portal preference: Qt's scheme, then the palette.
  EXPECT_TRUE(CombineSystemDark(P::kUnknown, P::kDark, false));
  EXPECT_FALSE(CombineSystemDark(P::kUnknown, P::kLight, true));
  EXPECT_TRUE(CombineSystemDark(P::kUnknown, P::kUnknown, true));
  EXPECT_FALSE(CombineSystemDark(P::kUnknown, P::kUnknown, false));
}

TEST(ThemeFollower, NoSessionBusMeansNoPortalPreference) {
  ThemeFollower follower;
  EXPECT_EQ(follower.portal_preference(), ColorPreference::kUnknown);
}

// Qt 5, and platforms without a color scheme (offscreen), follow the palette.
TEST(ThemeFollower, FollowsApplicationPaletteChanges) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  if (QGuiApplication::styleHints()->colorScheme() !=
      Qt::ColorScheme::Unknown) {
    GTEST_SKIP() << "platform reports a color scheme; palette is unused";
  }
#endif
  const QPalette original = QApplication::palette();
  ThemeFollower follower;
  QList<bool> changes;
  QObject::connect(&follower, &ThemeFollower::systemDarkChanged,
                   [&changes](bool dark) { changes.append(dark); });

  const bool started_dark = follower.system_dark();
  QApplication::setPalette(QPalette(started_dark ? QColor(0xf0, 0xf0, 0xf0)
                                                 : QColor(0x20, 0x20, 0x20)));
  EXPECT_EQ(follower.system_dark(), !started_dark);
  QApplication::setPalette(original);
  EXPECT_EQ(follower.system_dark(), started_dark);
  EXPECT_EQ(changes, QList<bool>({!started_dark, started_dark}));
}
