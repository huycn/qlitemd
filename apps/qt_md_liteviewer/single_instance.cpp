#include "single_instance.h"

#include <memory>

#include <QByteArray>
#include <QDeadlineTimer>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QThread>
#include <QTimer>

namespace {

constexpr char kAck = 'k';
constexpr int kConnectTimeoutMs = 1000;
constexpr int kDefaultForwardWaitMs = 3000;
constexpr int kRetryIntervalMs = 100;
// A peer that never finishes its message must not hold a socket forever.
constexpr int kServeTimeoutMs = 5000;

}  // namespace

SingleInstance::SingleInstance(const InstanceEndpoint& endpoint,
                               QObject* parent)
    : QObject(parent),
      endpoint_(endpoint),
      forward_wait_ms_(kDefaultForwardWaitMs) {}

SingleInstance::~SingleInstance() = default;

InstanceRole SingleInstance::Start(const HandoffMessage& message) {
  if (!endpoint_.IsValid()) {
    qWarning(
        "qtmdview: no private, short enough path for the instance socket; "
        "running alone");
    return InstanceRole::kStandalone;
  }
  if (Forward(message, kConnectTimeoutMs)) {
    return InstanceRole::kForwarded;
  }

  lock_ = std::make_unique<QLockFile>(endpoint_.lock_path);
  // 0 = never stale by age: the primary may run for days. A lock whose owner
  // died is still detected through its PID.
  lock_->setStaleLockTime(0);
  if (lock_->tryLock(0)) {
    if (Listen()) {
      return InstanceRole::kPrimary;
    }
    qWarning("qtmdview: cannot listen on %s; running alone",
             qPrintable(endpoint_.server_name));
    lock_.reset();
    return InstanceRole::kStandalone;
  }
  lock_.reset();

  // Another process holds the lock and is probably still starting; give it
  // a moment to listen.
  const QDeadlineTimer deadline(forward_wait_ms_);
  while (!deadline.hasExpired()) {
    QThread::msleep(kRetryIntervalMs);
    if (Forward(message, kConnectTimeoutMs)) {
      return InstanceRole::kForwarded;
    }
  }
  qWarning("qtmdview: running instance does not answer; running alone");
  return InstanceRole::kStandalone;
}

bool SingleInstance::Forward(const HandoffMessage& message,
                             int timeout_ms) const {
  QLocalSocket socket;
  if (!ConnectToInstance(&socket, endpoint_.server_name, timeout_ms)) {
    return false;
  }
  // Send nothing to an impostor: the paths alone are private.
  if (!PeerIsCurrentUser(&socket, PeerSide::kServer)) {
    qWarning("qtmdview: instance socket is owned by another user; ignoring it");
    return false;
  }
  socket.write(EncodeHandoff(message));
  if (!socket.waitForBytesWritten(timeout_ms)) {
    return false;
  }
  while (socket.bytesAvailable() < 1) {
    if (!socket.waitForReadyRead(timeout_ms)) {
      return false;
    }
  }
  char ack = 0;
  return socket.getChar(&ack) && ack == kAck;
}

bool SingleInstance::Listen() {
  // We hold the lock, so a socket file still present is left over from a
  // crash (Unix only; Windows pipes vanish with their process).
  QLocalServer::removeServer(endpoint_.server_name);
  server_ = new QLocalServer(this);
  server_->setObjectName(QStringLiteral("liteviewer_instance_server"));
  server_->setSocketOptions(QLocalServer::UserAccessOption);
  connect(server_, &QLocalServer::newConnection, this,
          &SingleInstance::OnNewConnection);
  return server_->listen(endpoint_.server_name);
}

void SingleInstance::OnNewConnection() {
  while (QLocalSocket* socket = server_->nextPendingConnection()) {
    ServeConnection(socket);
  }
}

void SingleInstance::ServeConnection(QLocalSocket* socket) {
  // The server parents the socket; it goes away once the peer is done.
  connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
  if (!PeerIsCurrentUser(socket, PeerSide::kClient)) {
    socket->abort();
    return;
  }
  QTimer::singleShot(kServeTimeoutMs, socket, [socket] { socket->abort(); });

  auto buffer = std::make_shared<QByteArray>();
  auto read = [this, socket, buffer] {
    buffer->append(socket->readAll());
    HandoffMessage message;
    switch (DecodeHandoff(*buffer, &message)) {
      case HandoffDecodeStatus::kIncomplete:
        return;
      case HandoffDecodeStatus::kInvalid:
        socket->abort();
        return;
      case HandoffDecodeStatus::kOk:
        break;
    }
    // Acknowledge before opening windows: the sender only waits to learn
    // that someone took the files.
    socket->putChar(kAck);
    socket->flush();
    socket->disconnectFromServer();
    emit messageReceived(message);
  };
  connect(socket, &QLocalSocket::readyRead, this, read);
  if (socket->bytesAvailable() > 0) {
    read();
  }
}
