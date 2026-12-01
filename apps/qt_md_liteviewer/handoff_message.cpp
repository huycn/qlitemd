#include "handoff_message.h"

#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QtEndian>

#include "document_files.h"

namespace {

constexpr int kHeaderBytes = 4;

const QLatin1String kVersionKey("v");
const QLatin1String kCwdKey("cwd");
const QLatin1String kFilesKey("files");
const QLatin1String kTokenKey("token");

}  // namespace

QByteArray EncodeHandoff(const HandoffMessage& message) {
  QJsonObject object;
  object.insert(kVersionKey, kHandoffVersion);
  object.insert(kCwdKey, message.cwd);
  object.insert(kFilesKey, QJsonArray::fromStringList(message.files));
  object.insert(kTokenKey, message.activation_token);
  const QByteArray payload =
      QJsonDocument(object).toJson(QJsonDocument::Compact);

  QByteArray frame(kHeaderBytes, '\0');
  qToBigEndian(static_cast<quint32>(payload.size()), frame.data());
  frame.append(payload);
  return frame;
}

HandoffDecodeStatus DecodeHandoff(const QByteArray& data,
                                  HandoffMessage* message) {
  if (data.size() < kHeaderBytes) {
    return HandoffDecodeStatus::kIncomplete;
  }
  const quint32 length = qFromBigEndian<quint32>(data.constData());
  if (length > static_cast<quint32>(kHandoffMaxPayloadBytes)) {
    return HandoffDecodeStatus::kInvalid;
  }
  const int frame_size = kHeaderBytes + static_cast<int>(length);
  if (data.size() < frame_size) {
    return HandoffDecodeStatus::kIncomplete;
  }
  // One message per connection: anything after the frame is a broken peer.
  if (data.size() > frame_size) {
    return HandoffDecodeStatus::kInvalid;
  }

  QJsonParseError error;
  const QJsonDocument document = QJsonDocument::fromJson(
      data.mid(kHeaderBytes, static_cast<int>(length)), &error);
  if (error.error != QJsonParseError::NoError || !document.isObject()) {
    return HandoffDecodeStatus::kInvalid;
  }
  const QJsonObject object = document.object();
  if (object.value(kVersionKey).toInt(-1) != kHandoffVersion) {
    return HandoffDecodeStatus::kInvalid;
  }
  const QJsonValue cwd = object.value(kCwdKey);
  const QJsonValue files = object.value(kFilesKey);
  const QJsonValue token = object.value(kTokenKey);
  if (!cwd.isString() || !files.isArray() ||
      !(token.isString() || token.isUndefined())) {
    return HandoffDecodeStatus::kInvalid;
  }

  HandoffMessage decoded;
  decoded.cwd = cwd.toString();
  for (const QJsonValue& file : files.toArray()) {
    if (!file.isString()) {
      return HandoffDecodeStatus::kInvalid;
    }
    decoded.files.append(file.toString());
  }
  decoded.activation_token = token.toString();
  if (message != nullptr) {
    *message = decoded;
  }
  return HandoffDecodeStatus::kOk;
}

QStringList ResolveHandoffPaths(const HandoffMessage& message) {
  QStringList paths;
  const QDir cwd(message.cwd);
  for (const QString& file : message.files) {
    if (file.isEmpty()) {
      continue;
    }
    paths.append(NormalizePath(cwd.absoluteFilePath(file)));
  }
  return paths;
}

QString InstanceServerName(const QString& user_key) {
  const QByteArray hash =
      QCryptographicHash::hash(user_key.toUtf8(), QCryptographicHash::Sha256)
          .toHex()
          .left(16);
  return QStringLiteral("qtmdview-") + QString::fromLatin1(hash);
}
