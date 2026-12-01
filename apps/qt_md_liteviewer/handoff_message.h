#ifndef FILE_APPS_QT_MD_LITEVIEWER_HANDOFF_MESSAGE_H_
#define FILE_APPS_QT_MD_LITEVIEWER_HANDOFF_MESSAGE_H_

#include <QByteArray>
#include <QString>
#include <QStringList>

// What a second qtmdview launch hands to the running instance.
struct HandoffMessage {
  // Working directory of the launching process; relative paths resolve here.
  QString cwd;
  QStringList files;
  // Wayland xdg-activation token of the launch, empty when there is none.
  QString activation_token;
};

enum class HandoffDecodeStatus {
  kOk,
  // More bytes are needed.
  kIncomplete,
  // Malformed, oversized, unknown version or trailing data: drop the peer.
  kInvalid,
};

// Bumped when the JSON fields change incompatibly.
constexpr int kHandoffVersion = 1;
// A hand-off carries paths only; anything larger is not ours.
constexpr int kHandoffMaxPayloadBytes = 1024 * 1024;

// Frame: 4-byte big-endian payload length, then UTF-8 JSON
// {"v":1,"cwd":...,"files":[...],"token":...}.
QByteArray EncodeHandoff(const HandoffMessage& message);
// Decodes one frame that must span all of |data|. |message| is written only
// on kOk.
HandoffDecodeStatus DecodeHandoff(const QByteArray& data,
                                  HandoffMessage* message);

// Absolute, clean paths: relative entries resolve against message.cwd.
QStringList ResolveHandoffPaths(const HandoffMessage& message);

// Local server name for one user. |user_key| identifies the user (the home
// directory works); it is hashed so the name stays short and path-safe.
QString InstanceServerName(const QString& user_key);

#endif  // FILE_APPS_QT_MD_LITEVIEWER_HANDOFF_MESSAGE_H_
