#ifndef FILE_APPS_QT_MD_LITEVIEWER_SINGLE_INSTANCE_H_
#define FILE_APPS_QT_MD_LITEVIEWER_SINGLE_INSTANCE_H_

#include <memory>

#include <QObject>
#include <QString>

#include "handoff_message.h"
#include "instance_security.h"

class QLocalServer;
class QLocalSocket;
class QLockFile;

enum class InstanceRole {
  // This process listens and owns the windows.
  kPrimary,
  // A running instance accepted the message; this process should exit.
  kForwarded,
  // Neither worked (no safe endpoint, or the primary is stuck starting up);
  // run alone.
  kStandalone,
};

// One qtmdview process per user owns every window. Later launches hand their
// files over a QLocalSocket and exit.
//
// A lock file next to the socket decides who may listen. Without it, two
// launches racing past a failed connect would both remove the socket and
// listen, and one would end up orphaned. QLockFile also notices a lock left
// by a crashed process, so the next launch takes over. Both ends check that
// the other runs as the same user; see instance_security.h.
class SingleInstance : public QObject {
  Q_OBJECT

 public:
  explicit SingleInstance(const InstanceEndpoint& endpoint,
                          QObject* parent = nullptr);
  ~SingleInstance() override;

  // Hands |message| to a running instance, or becomes it. Blocks for at most
  // about forward_wait_ms() when another process holds the lock but does
  // not answer yet.
  InstanceRole Start(const HandoffMessage& message);

  const InstanceEndpoint& endpoint() const { return endpoint_; }
  int forward_wait_ms() const { return forward_wait_ms_; }
  void set_forward_wait_ms(int ms) { forward_wait_ms_ = ms; }

 signals:
  // Emitted on the primary for each launch handed over. The sender has been
  // acknowledged already.
  void messageReceived(const HandoffMessage& message);

 private:
  bool Forward(const HandoffMessage& message, int timeout_ms) const;
  bool Listen();
  void OnNewConnection();
  void ServeConnection(QLocalSocket* socket);

  InstanceEndpoint endpoint_;
  int forward_wait_ms_;
  std::unique_ptr<QLockFile> lock_;
  QLocalServer* server_ = nullptr;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_SINGLE_INSTANCE_H_
