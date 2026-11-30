#ifndef FILE_APPS_QT_MD_LITEVIEWER_PORTAL_COLOR_SCHEME_H_
#define FILE_APPS_QT_MD_LITEVIEWER_PORTAL_COLOR_SCHEME_H_

#include <QObject>
#include <QString>

#include "theme_follower.h"

class QDBusVariant;

// The desktop's dark/light preference from xdg-desktop-portal
// (org.freedesktop.appearance color-scheme). Linux only.
//
// Qt's own color scheme comes from its platform theme, which can disagree
// with the desktop: the KDE theme reads kdeglobals and reports Light when no
// color scheme is set there, even if the user prefers dark through the
// portal. The portal is the cross-desktop source, so ThemeFollower asks it
// first.
class PortalColorScheme : public QObject {
  Q_OBJECT

 public:
  // Reads the current value (blocking briefly) and subscribes to changes.
  // Without a session bus or portal, preference() stays kUnknown.
  explicit PortalColorScheme(QObject* parent = nullptr);
  ~PortalColorScheme() override;

  ColorPreference preference() const { return preference_; }

 signals:
  void preferenceChanged();

 private slots:
  void OnSettingChanged(const QString& name_space, const QString& key,
                        const QDBusVariant& value);

 private:
  ColorPreference preference_ = ColorPreference::kUnknown;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_PORTAL_COLOR_SCHEME_H_
