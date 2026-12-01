#ifndef FILE_APPS_QT_MD_LITEVIEWER_INSTANCE_SECURITY_H_
#define FILE_APPS_QT_MD_LITEVIEWER_INSTANCE_SECURITY_H_

#include <QString>
#include <QtGlobal>

class QLocalSocket;

// Where the single-instance socket and its lock live.
//
// Threat model: another local account must not be able to pose as the
// running qtmdview (it would learn the paths being opened and swallow the
// launch) nor talk to ours. Two layers:
// - Location: on Unix both files go in a directory only this user can write
//   ($XDG_RUNTIME_DIR, else a checked 0700 directory in the temp dir), so no
//   one else can create them first. Windows pipe names are machine-wide, so
//   the name carries the session and the lock lives in the per-user temp.
// - Peer check: each side verifies the other end runs as the same user
//   before trusting it, which also covers a squatted Windows pipe.
struct InstanceEndpoint {
  // Full socket path on Unix; pipe name on Windows.
  QString server_name;
  QString lock_path;

  bool IsValid() const {
    return !server_name.isEmpty() && !lock_path.isEmpty();
  }
};

// Invalid when no safe location exists; the caller then runs standalone.
InstanceEndpoint DefaultInstanceEndpoint(const QString& user_key);

#ifndef Q_OS_WIN
// True when |path| is a real directory (not a symlink) owned by this user
// with no group or other permissions.
bool IsPrivateDirectory(const QString& path);
// $XDG_RUNTIME_DIR when it is private, else <temp>/qtmdview-<uid> (created
// 0700 on demand). Empty when neither is private, e.g. someone else created
// the fallback directory first.
QString PrivateRuntimeDir();
#endif

// Which end of the connection |socket| talks to.
enum class PeerSide {
  kServer,
  kClient,
};

// True when the process at the other end of |socket| runs as this user.
// Fails closed: any error means false.
bool PeerIsCurrentUser(QLocalSocket* socket, PeerSide peer);

// Connects |socket| to |server_name|. On Windows the pipe is opened at
// identification level, so the server cannot impersonate this process.
bool ConnectToInstance(QLocalSocket* socket, const QString& server_name,
                       int timeout_ms);

#endif  // FILE_APPS_QT_MD_LITEVIEWER_INSTANCE_SECURITY_H_
