#include "theme_follower.h"

#include <QColor>
#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>
#include <QtGlobal>

#ifdef QLITEMD_LITEVIEWER_PORTAL
#include "portal_color_scheme.h"
#endif

namespace {

// QColor::lightness() is 0..255; below the middle reads as dark.
constexpr int kDarkLightnessLimit = 128;

}  // namespace

bool ParseThemeMode(const QString& text, ThemeMode* mode) {
  const QString name = text.trimmed().toLower();
  ThemeMode parsed;
  if (name == QLatin1String("auto")) {
    parsed = ThemeMode::kAuto;
  } else if (name == QLatin1String("light")) {
    parsed = ThemeMode::kLight;
  } else if (name == QLatin1String("dark")) {
    parsed = ThemeMode::kDark;
  } else {
    return false;
  }
  if (mode != nullptr) {
    *mode = parsed;
  }
  return true;
}

QString ThemeModeName(ThemeMode mode) {
  switch (mode) {
    case ThemeMode::kLight:
      return QStringLiteral("light");
    case ThemeMode::kDark:
      return QStringLiteral("dark");
    case ThemeMode::kAuto:
      break;
  }
  return QStringLiteral("auto");
}

MarkdownTheme ResolveTheme(ThemeMode mode, bool system_dark) {
  switch (mode) {
    case ThemeMode::kLight:
      return MarkdownTheme::Light;
    case ThemeMode::kDark:
      return MarkdownTheme::Dark;
    case ThemeMode::kAuto:
      break;
  }
  return system_dark ? MarkdownTheme::Dark : MarkdownTheme::Light;
}

bool IsDarkPalette(const QPalette& palette) {
  return palette.color(QPalette::Window).lightness() < kDarkLightnessLimit;
}

ColorPreference PortalColorPreference(uint value) {
  switch (value) {
    case 1:
      return ColorPreference::kDark;
    case 2:
      return ColorPreference::kLight;
    default:
      return ColorPreference::kUnknown;
  }
}

bool CombineSystemDark(ColorPreference portal, ColorPreference platform,
                       bool palette_dark) {
  for (ColorPreference preference : {portal, platform}) {
    if (preference != ColorPreference::kUnknown) {
      return preference == ColorPreference::kDark;
    }
  }
  return palette_dark;
}

ThemeFollower::ThemeFollower(QObject* parent) : QObject(parent) {
#ifdef QLITEMD_LITEVIEWER_PORTAL
  portal_ = new PortalColorScheme(this);
  connect(portal_, &PortalColorScheme::preferenceChanged, this,
          &ThemeFollower::Refresh);
#endif
  dark_ = DetectDark();
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, this,
          &ThemeFollower::Refresh);
#endif
  // Palette changes cover Qt 5 and platforms without a color scheme.
  if (QCoreApplication* app = QCoreApplication::instance()) {
    app->installEventFilter(this);
  }
}

ThemeFollower::~ThemeFollower() = default;

void ThemeFollower::RequestAppColorScheme(ThemeMode mode) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
  Qt::ColorScheme scheme = Qt::ColorScheme::Unknown;
  if (mode == ThemeMode::kLight) {
    scheme = Qt::ColorScheme::Light;
  } else if (mode == ThemeMode::kDark) {
    scheme = Qt::ColorScheme::Dark;
  }
  QGuiApplication::styleHints()->setColorScheme(scheme);
#else
  Q_UNUSED(mode);
#endif
}

bool ThemeFollower::eventFilter(QObject* watched, QEvent* event) {
  if (watched == QCoreApplication::instance() &&
      event->type() == QEvent::ApplicationPaletteChange) {
    Refresh();
  }
  return QObject::eventFilter(watched, event);
}

ColorPreference ThemeFollower::portal_preference() const {
#ifdef QLITEMD_LITEVIEWER_PORTAL
  if (portal_ != nullptr) {
    return portal_->preference();
  }
#endif
  return ColorPreference::kUnknown;
}

bool ThemeFollower::DetectDark() const {
  ColorPreference platform = ColorPreference::kUnknown;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
  switch (QGuiApplication::styleHints()->colorScheme()) {
    case Qt::ColorScheme::Dark:
      platform = ColorPreference::kDark;
      break;
    case Qt::ColorScheme::Light:
      platform = ColorPreference::kLight;
      break;
    default:
      break;
  }
#endif
  return CombineSystemDark(portal_preference(), platform,
                           IsDarkPalette(QGuiApplication::palette()));
}

void ThemeFollower::Refresh() {
  const bool dark = DetectDark();
  if (dark == dark_) {
    return;
  }
  dark_ = dark;
  emit systemDarkChanged(dark);
}
