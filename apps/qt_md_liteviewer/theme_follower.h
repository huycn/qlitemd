#ifndef FILE_APPS_QT_MD_LITEVIEWER_THEME_FOLLOWER_H_
#define FILE_APPS_QT_MD_LITEVIEWER_THEME_FOLLOWER_H_

#include <QObject>
#include <QString>

#include "markdown_types.h"

class PortalColorScheme;
class QEvent;
class QPalette;

// What the user picked in View > Theme (or --theme).
enum class ThemeMode {
  kAuto,
  kLight,
  kDark,
};

// "auto", "light", "dark" (case-insensitive). False leaves |mode| untouched.
bool ParseThemeMode(const QString& text, ThemeMode* mode);
QString ThemeModeName(ThemeMode mode);
// Auto follows |system_dark|; Light and Dark ignore it.
MarkdownTheme ResolveTheme(ThemeMode mode, bool system_dark);
// The palette fallback when the platform reports no color scheme.
bool IsDarkPalette(const QPalette& palette);

// A dark/light preference from one source; kUnknown defers to the next.
enum class ColorPreference {
  kUnknown,
  kLight,
  kDark,
};

// org.freedesktop.appearance color-scheme: 1 = prefer dark, 2 = prefer
// light, 0 and anything else = no preference.
ColorPreference PortalColorPreference(uint value);
// The first known of |portal| and |platform| (Qt's color scheme) wins;
// with neither, |palette_dark| decides.
bool CombineSystemDark(ColorPreference portal, ColorPreference platform,
                       bool palette_dark);

// Tracks whether the desktop is in dark mode. Sources, first known wins:
// 1. Linux: the xdg-desktop-portal color-scheme (see PortalColorScheme).
// 2. Qt 6.5+: QStyleHints::colorScheme from the platform theme.
// 3. Palette lightness, for Qt 5 and platforms reporting Unknown.
class ThemeFollower : public QObject {
  Q_OBJECT

 public:
  explicit ThemeFollower(QObject* parent = nullptr);
  ~ThemeFollower() override;

  // Asks the platform for the app's own color scheme so the window frame,
  // menus and palette match a forced Light or Dark. kAuto hands control back
  // to the desktop. Qt 6.8+ only; a no-op before that, where only the
  // document follows the forced mode.
  static void RequestAppColorScheme(ThemeMode mode);

  // Read fresh rather than cached: right after RequestAppColorScheme the
  // change signal may not have arrived yet.
  bool system_dark() const { return DetectDark(); }
  // What the portal said; kUnknown without a portal or off Linux.
  ColorPreference portal_preference() const;

 signals:
  void systemDarkChanged(bool dark);

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

 private:
  bool DetectDark() const;
  void Refresh();

  // Null off Linux or when built without Qt DBus.
  PortalColorScheme* portal_ = nullptr;
  bool dark_ = false;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_THEME_FOLLOWER_H_
