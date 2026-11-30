#include "portal_color_scheme.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QVariant>

namespace {

constexpr char kService[] = "org.freedesktop.portal.Desktop";
constexpr char kPath[] = "/org/freedesktop/portal/desktop";
constexpr char kInterface[] = "org.freedesktop.portal.Settings";
constexpr char kNamespace[] = "org.freedesktop.appearance";
constexpr char kKey[] = "color-scheme";
// A missing or stuck portal must not delay startup noticeably.
constexpr int kCallTimeoutMs = 500;

// ReadOne answers with v; the older Read with v wrapping another v.
QVariant Unwrap(QVariant value) {
  while (value.userType() == qMetaTypeId<QDBusVariant>()) {
    value = value.value<QDBusVariant>().variant();
  }
  return value;
}

ColorPreference FromVariant(const QVariant& value) {
  bool ok = false;
  const uint scheme = Unwrap(value).toUInt(&ok);
  return ok ? PortalColorPreference(scheme) : ColorPreference::kUnknown;
}

ColorPreference Read(QDBusConnection& bus, const QString& method) {
  QDBusMessage call = QDBusMessage::createMethodCall(
      QLatin1String(kService), QLatin1String(kPath), QLatin1String(kInterface),
      method);
  call << QString::fromLatin1(kNamespace) << QString::fromLatin1(kKey);
  const QDBusMessage reply = bus.call(call, QDBus::Block, kCallTimeoutMs);
  if (reply.type() != QDBusMessage::ReplyMessage ||
      reply.arguments().isEmpty()) {
    return ColorPreference::kUnknown;
  }
  return FromVariant(reply.arguments().constFirst());
}

}  // namespace

PortalColorScheme::PortalColorScheme(QObject* parent) : QObject(parent) {
  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) {
    return;
  }
  // ReadOne arrived in portal version 2 (2023); Read covers older portals.
  preference_ = Read(bus, QStringLiteral("ReadOne"));
  if (preference_ == ColorPreference::kUnknown) {
    preference_ = Read(bus, QStringLiteral("Read"));
  }
  bus.connect(QLatin1String(kService), QLatin1String(kPath),
              QLatin1String(kInterface), QStringLiteral("SettingChanged"), this,
              SLOT(OnSettingChanged(QString, QString, QDBusVariant)));
}

PortalColorScheme::~PortalColorScheme() = default;

void PortalColorScheme::OnSettingChanged(const QString& name_space,
                                         const QString& key,
                                         const QDBusVariant& value) {
  if (name_space != QLatin1String(kNamespace) || key != QLatin1String(kKey)) {
    return;
  }
  const ColorPreference preference = FromVariant(value.variant());
  if (preference == preference_) {
    return;
  }
  preference_ = preference;
  emit preferenceChanged();
}
