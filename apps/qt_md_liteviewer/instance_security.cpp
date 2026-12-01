#include "instance_security.h"

#include <QDir>
#include <QFile>
#include <QLocalSocket>
#include <QtGlobal>

#include "handoff_message.h"

#ifdef Q_OS_WIN
#include <string>

#include "win_pipe_security.h"
#else
#include <unistd.h>

#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/types.h>
#endif

namespace {

#ifndef Q_OS_WIN
// sockaddr_un.sun_path is 104 bytes on macOS and 108 on Linux.
constexpr int kMaxSocketPathBytes = 100;
#endif

}  // namespace

#ifndef Q_OS_WIN

bool IsPrivateDirectory(const QString& path) {
  if (path.isEmpty()) {
    return false;
  }
  struct stat info{};
  // lstat: a symlink planted by someone else must not count.
  if (::lstat(QFile::encodeName(path).constData(), &info) != 0) {
    return false;
  }
  return S_ISDIR(info.st_mode) && info.st_uid == ::geteuid() &&
         (info.st_mode & (S_IRWXG | S_IRWXO)) == 0;
}

QString PrivateRuntimeDir() {
  const QString runtime = qEnvironmentVariable("XDG_RUNTIME_DIR");
  if (IsPrivateDirectory(runtime)) {
    return runtime;
  }
  const QString fallback =
      QDir(QDir::tempPath())
          .filePath(QStringLiteral("qtmdview-%1")
                        .arg(static_cast<qulonglong>(::geteuid())));
  // An existing directory is fine as long as it passes the check below.
  ::mkdir(QFile::encodeName(fallback).constData(), S_IRWXU);
  return IsPrivateDirectory(fallback) ? fallback : QString();
}

InstanceEndpoint DefaultInstanceEndpoint(const QString& user_key) {
  const QString dir = PrivateRuntimeDir();
  if (dir.isEmpty()) {
    return {};
  }
  InstanceEndpoint endpoint;
  endpoint.server_name = QDir(dir).filePath(InstanceServerName(user_key));
  if (QFile::encodeName(endpoint.server_name).size() > kMaxSocketPathBytes) {
    return {};
  }
  endpoint.lock_path = endpoint.server_name + QStringLiteral(".lock");
  return endpoint;
}

bool PeerIsCurrentUser(QLocalSocket* socket, PeerSide /*peer*/) {
  const qintptr fd = socket->socketDescriptor();
  if (fd < 0) {
    return false;
  }
#ifdef Q_OS_LINUX
  struct ucred credentials{};
  socklen_t size = sizeof(credentials);
  if (::getsockopt(static_cast<int>(fd), SOL_SOCKET, SO_PEERCRED, &credentials,
                   &size) != 0) {
    return false;
  }
  return credentials.uid == ::geteuid();
#else
  uid_t uid = 0;
  gid_t gid = 0;
  if (::getpeereid(static_cast<int>(fd), &uid, &gid) != 0) {
    return false;
  }
  return uid == ::geteuid();
#endif
}

bool ConnectToInstance(QLocalSocket* socket, const QString& server_name,
                       int timeout_ms) {
  socket->connectToServer(server_name);
  return socket->waitForConnected(timeout_ms);
}

#else  // Q_OS_WIN

InstanceEndpoint DefaultInstanceEndpoint(const QString& user_key) {
  InstanceEndpoint endpoint;
  // Pipe names are shared by every session on the machine.
  endpoint.server_name = InstanceServerName(user_key) +
                         QStringLiteral("-s%1").arg(CurrentSessionId());
  // %TEMP% is per user on Windows.
  endpoint.lock_path =
      QDir(QDir::tempPath())
          .filePath(endpoint.server_name + QStringLiteral(".lock"));
  return endpoint;
}

bool PeerIsCurrentUser(QLocalSocket* socket, PeerSide peer) {
  const qintptr handle = socket->socketDescriptor();
  if (handle == 0 || handle == -1) {
    return false;
  }
  return PipePeerIsCurrentUser(reinterpret_cast<void*>(handle),
                               peer == PeerSide::kServer);
}

bool ConnectToInstance(QLocalSocket* socket, const QString& server_name,
                       int timeout_ms) {
  const std::wstring path =
      (QStringLiteral("\\\\.\\pipe\\") + server_name).toStdWString();
  void* pipe = OpenPipeIdentifyOnly(path.c_str(),
                                    static_cast<unsigned long>(timeout_ms));
  if (pipe == nullptr) {
    return false;
  }
  // QLocalSocket owns the handle from here and closes it.
  if (!socket->setSocketDescriptor(reinterpret_cast<qintptr>(pipe))) {
    ClosePipe(pipe);
    return false;
  }
  return true;
}

#endif  // Q_OS_WIN
