#include "instance_security.h"

#include <QtGlobal>

#include <gtest/gtest.h>

#ifndef Q_OS_WIN

#include <unistd.h>

#include <sys/stat.h>

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "handoff_message.h"

namespace {

// Sets an environment variable for one test and restores it afterwards.
class ScopedEnv {
 public:
  ScopedEnv(const char* name, const QString& value)
      : name_(name),
        had_value_(qEnvironmentVariableIsSet(name)),
        old_value_(qgetenv(name)) {
    qputenv(name, QFile::encodeName(value));
  }
  ~ScopedEnv() {
    if (had_value_) {
      qputenv(name_, old_value_);
    } else {
      qunsetenv(name_);
    }
  }
  ScopedEnv(const ScopedEnv&) = delete;
  ScopedEnv& operator=(const ScopedEnv&) = delete;

 private:
  const char* name_;
  bool had_value_;
  QByteArray old_value_;
};

bool ChangeMode(const QString& path, mode_t mode) {
  return ::chmod(QFile::encodeName(path).constData(), mode) == 0;
}

QString UidDirName() {
  return QStringLiteral("qtmdview-%1")
      .arg(static_cast<qulonglong>(::geteuid()));
}

}  // namespace

TEST(InstanceSecurity, PrivateDirectoryRules) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  // QTemporaryDir creates 0700.
  EXPECT_TRUE(IsPrivateDirectory(dir.path()));

  ASSERT_TRUE(ChangeMode(dir.path(), 0750));
  EXPECT_FALSE(IsPrivateDirectory(dir.path()));
  ASSERT_TRUE(ChangeMode(dir.path(), 0700));

  const QString link = dir.path() + QStringLiteral("-link");
  ASSERT_TRUE(QFile::link(dir.path(), link));
  EXPECT_FALSE(IsPrivateDirectory(link));
  QFile::remove(link);

  const QString file = dir.filePath(QStringLiteral("file"));
  {
    QFile handle(file);
    ASSERT_TRUE(handle.open(QIODevice::WriteOnly));
  }
  EXPECT_FALSE(IsPrivateDirectory(file));
  EXPECT_FALSE(IsPrivateDirectory(dir.filePath(QStringLiteral("missing"))));
  EXPECT_FALSE(IsPrivateDirectory(QString()));
}

TEST(InstanceSecurity, RuntimeDirPrefersXdgRuntimeDir) {
  QTemporaryDir runtime;
  ASSERT_TRUE(runtime.isValid());
  ScopedEnv xdg("XDG_RUNTIME_DIR", runtime.path());
  EXPECT_EQ(PrivateRuntimeDir(), runtime.path());
}

TEST(InstanceSecurity, RuntimeDirFallsBackToPrivateTempSubdir) {
  QTemporaryDir open_runtime;
  QTemporaryDir temp;
  ASSERT_TRUE(open_runtime.isValid() && temp.isValid());
  ASSERT_TRUE(ChangeMode(open_runtime.path(), 0755));
  ScopedEnv xdg("XDG_RUNTIME_DIR", open_runtime.path());
  ScopedEnv tmpdir("TMPDIR", temp.path());

  const QString expected = QDir(temp.path()).filePath(UidDirName());
  EXPECT_EQ(PrivateRuntimeDir(), expected);
  EXPECT_TRUE(IsPrivateDirectory(expected));
  // Reused on the next call.
  EXPECT_EQ(PrivateRuntimeDir(), expected);
}

TEST(InstanceSecurity, RuntimeDirRefusesAnOpenFallback) {
  QTemporaryDir temp;
  ASSERT_TRUE(temp.isValid());
  ScopedEnv xdg("XDG_RUNTIME_DIR", QString());
  ScopedEnv tmpdir("TMPDIR", temp.path());
  // As if someone else had created it first and left it writable.
  const QString squatted = QDir(temp.path()).filePath(UidDirName());
  ASSERT_TRUE(QDir().mkdir(squatted));
  ASSERT_TRUE(ChangeMode(squatted, 0777));
  EXPECT_TRUE(PrivateRuntimeDir().isEmpty());
  EXPECT_FALSE(DefaultInstanceEndpoint(QStringLiteral("/home/u")).IsValid());
}

TEST(InstanceSecurity, EndpointLivesInTheRuntimeDir) {
  QTemporaryDir runtime;
  ASSERT_TRUE(runtime.isValid());
  ScopedEnv xdg("XDG_RUNTIME_DIR", runtime.path());
  const InstanceEndpoint endpoint =
      DefaultInstanceEndpoint(QStringLiteral("/home/u"));
  ASSERT_TRUE(endpoint.IsValid());
  EXPECT_EQ(endpoint.server_name,
            QDir(runtime.path())
                .filePath(InstanceServerName(QStringLiteral("/home/u"))));
  EXPECT_EQ(endpoint.lock_path, endpoint.server_name + QStringLiteral(".lock"));
}

TEST(InstanceSecurity, EndpointRejectsSocketPathsTooLongForUnix) {
  QTemporaryDir root;
  ASSERT_TRUE(root.isValid());
  const QString deep = root.filePath(QString(120, QLatin1Char('d')).left(100));
  ASSERT_TRUE(QDir().mkpath(deep));
  ASSERT_TRUE(ChangeMode(deep, 0700));
  ScopedEnv xdg("XDG_RUNTIME_DIR", deep);
  EXPECT_FALSE(DefaultInstanceEndpoint(QStringLiteral("/home/u")).IsValid());
}

#else  // Q_OS_WIN

TEST(InstanceSecurity, PipeNameCarriesTheSession) {
  const InstanceEndpoint endpoint =
      DefaultInstanceEndpoint(QStringLiteral("C:/Users/u"));
  ASSERT_TRUE(endpoint.IsValid());
  EXPECT_TRUE(endpoint.server_name.contains(QStringLiteral("-s")));
  EXPECT_TRUE(endpoint.lock_path.endsWith(endpoint.server_name +
                                          QStringLiteral(".lock")));
}

#endif  // Q_OS_WIN
