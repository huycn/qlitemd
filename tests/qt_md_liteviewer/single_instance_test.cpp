#include "single_instance.h"

#include <atomic>
#include <thread>

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QTemporaryDir>
#include <QUuid>

#include <gtest/gtest.h>

#include "instance_security.h"

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

namespace {

constexpr int kWaitMs = 10000;

// A fresh endpoint per test, so runs never meet a user's qtmdview or each
// other. On Unix the socket sits in |dir| (QTemporaryDir is 0700, like the
// real runtime directory).
InstanceEndpoint UniqueEndpoint(const QTemporaryDir& dir) {
  const QString name = QStringLiteral("qtmdview-test-") +
                       QUuid::createUuid().toString(QUuid::Id128).left(12);
  InstanceEndpoint endpoint;
#ifdef Q_OS_WIN
  endpoint.server_name = name;
#else
  endpoint.server_name = dir.filePath(name);
#endif
  endpoint.lock_path = dir.filePath(name + QStringLiteral(".lock"));
  return endpoint;
}

HandoffMessage Message(const QStringList& files) {
  HandoffMessage message;
  message.cwd = QDir::currentPath();
  message.files = files;
  message.activation_token = QStringLiteral("token");
  return message;
}

// Keeps this thread's event loop turning until |done| or the deadline. The
// primary lives on this thread, so a blocking client here would deadlock.
void PumpUntil(const std::atomic<bool>& done) {
  const QDeadlineTimer deadline(kWaitMs);
  while (!done && !deadline.hasExpired()) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
  }
}

// Runs Start() on a second "process": a thread with its own SingleInstance.
InstanceRole StartElsewhere(const InstanceEndpoint& endpoint,
                            const HandoffMessage& message,
                            int forward_wait_ms = 3000) {
  std::atomic<bool> done{false};
  InstanceRole role = InstanceRole::kStandalone;
  std::thread client([&] {
    SingleInstance other(endpoint);
    other.set_forward_wait_ms(forward_wait_ms);
    role = other.Start(message);
    done = true;
  });
  PumpUntil(done);
  client.join();
  return role;
}

// Lets the primary finish reading a connection that was just acknowledged.
void PumpEvents() {
  const QDeadlineTimer deadline(100);
  while (!deadline.hasExpired()) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
  }
}

}  // namespace

TEST(SingleInstance, FirstStartBecomesPrimary) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  SingleInstance primary(UniqueEndpoint(dir));
  EXPECT_EQ(primary.Start(Message({})), InstanceRole::kPrimary);
}

TEST(SingleInstance, InvalidEndpointRunsAlone) {
  SingleInstance instance{InstanceEndpoint()};
  EXPECT_EQ(instance.Start(Message({})), InstanceRole::kStandalone);
}

TEST(SingleInstance, SecondStartForwardsItsMessage) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const InstanceEndpoint endpoint = UniqueEndpoint(dir);
  SingleInstance primary(endpoint);
  ASSERT_EQ(primary.Start(Message({})), InstanceRole::kPrimary);

  QList<HandoffMessage> received;
  QObject::connect(
      &primary, &SingleInstance::messageReceived,
      [&received](const HandoffMessage& message) { received.append(message); });

  const HandoffMessage sent =
      Message({QStringLiteral("a.md"), QStringLiteral("b.md")});
  EXPECT_EQ(StartElsewhere(endpoint, sent), InstanceRole::kForwarded);
  PumpEvents();
  ASSERT_EQ(received.size(), 1);
  EXPECT_EQ(received.first().files, sent.files);
  EXPECT_EQ(received.first().cwd, sent.cwd);
  EXPECT_EQ(received.first().activation_token, sent.activation_token);

  // The primary keeps serving later launches.
  EXPECT_EQ(StartElsewhere(endpoint, Message({})), InstanceRole::kForwarded);
  PumpEvents();
  EXPECT_EQ(received.size(), 2);
}

TEST(SingleInstance, NextStartTakesOverAfterThePrimaryIsGone) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const InstanceEndpoint endpoint = UniqueEndpoint(dir);
  {
    SingleInstance primary(endpoint);
    ASSERT_EQ(primary.Start(Message({})), InstanceRole::kPrimary);
  }
  SingleInstance next(endpoint);
  EXPECT_EQ(next.Start(Message({})), InstanceRole::kPrimary);
}

#ifndef Q_OS_WIN
// A crash leaves the socket file behind; Unix only, since Windows pipes go
// away with their process.
TEST(SingleInstance, StaleSocketFileIsReplaced) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const InstanceEndpoint endpoint = UniqueEndpoint(dir);
  {
    QFile stale(endpoint.server_name);
    ASSERT_TRUE(stale.open(QIODevice::WriteOnly));
  }
  SingleInstance primary(endpoint);
  EXPECT_EQ(primary.Start(Message({})), InstanceRole::kPrimary);
  EXPECT_EQ(StartElsewhere(endpoint, Message({})), InstanceRole::kForwarded);
}
#endif

TEST(SingleInstance, RunsAloneWhenTheLockHolderNeverAnswers) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const InstanceEndpoint endpoint = UniqueEndpoint(dir);
  // Someone else holds the lock but is not listening (stuck starting up).
  QLockFile held(endpoint.lock_path);
  ASSERT_TRUE(held.tryLock(0));
  EXPECT_EQ(StartElsewhere(endpoint, Message({}), 300),
            InstanceRole::kStandalone);
}

TEST(SingleInstance, DropsMalformedPeersAndKeepsServing) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const InstanceEndpoint endpoint = UniqueEndpoint(dir);
  SingleInstance primary(endpoint);
  ASSERT_EQ(primary.Start(Message({})), InstanceRole::kPrimary);
  int received = 0;
  QObject::connect(&primary, &SingleInstance::messageReceived,
                   [&received](const HandoffMessage&) { ++received; });

  std::atomic<bool> done{false};
  bool closed_without_ack = false;
  std::thread client([&] {
    QLocalSocket socket;
    if (ConnectToInstance(&socket, endpoint.server_name, kWaitMs)) {
      socket.write(QByteArray("\0\0\0\x05hello", 9));
      socket.waitForBytesWritten(kWaitMs);
      // The server aborts the connection instead of acknowledging.
      socket.waitForDisconnected(kWaitMs);
      closed_without_ack = socket.bytesAvailable() == 0 &&
                           socket.state() == QLocalSocket::UnconnectedState;
    }
    done = true;
  });
  PumpUntil(done);
  client.join();
  EXPECT_TRUE(closed_without_ack);
  EXPECT_EQ(received, 0);

  EXPECT_EQ(StartElsewhere(endpoint, Message({QStringLiteral("a.md")})),
            InstanceRole::kForwarded);
  PumpEvents();
  EXPECT_EQ(received, 1);
}

// Both ends of a real connection see the same user. The other-user case
// needs a second account and is checked by hand.
TEST(InstanceSecurity, PeersOfOneProcessAreTheSameUser) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const InstanceEndpoint endpoint = UniqueEndpoint(dir);
  QLocalServer server;
  ASSERT_TRUE(server.listen(endpoint.server_name));

  std::atomic<bool> done{false};
  bool client_sees_owner = false;
  std::thread client([&] {
    QLocalSocket socket;
    if (ConnectToInstance(&socket, endpoint.server_name, kWaitMs)) {
      client_sees_owner = PeerIsCurrentUser(&socket, PeerSide::kServer);
      // Stay connected until the server side has checked too.
      socket.waitForReadyRead(kWaitMs);
    }
    done = true;
  });
  ASSERT_TRUE(server.waitForNewConnection(kWaitMs));
  QLocalSocket* accepted = server.nextPendingConnection();
  ASSERT_NE(accepted, nullptr);
  EXPECT_TRUE(PeerIsCurrentUser(accepted, PeerSide::kClient));
  accepted->write("x");
  accepted->flush();
  PumpUntil(done);
  client.join();
  EXPECT_TRUE(client_sees_owner);
}

TEST(InstanceSecurity, UnconnectedSocketIsNotTrusted) {
  QLocalSocket socket;
  EXPECT_FALSE(PeerIsCurrentUser(&socket, PeerSide::kServer));
  EXPECT_FALSE(PeerIsCurrentUser(&socket, PeerSide::kClient));
}

TEST(InstanceSecurity, ConnectFailsWithoutAServer) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  QLocalSocket socket;
  EXPECT_FALSE(
      ConnectToInstance(&socket, UniqueEndpoint(dir).server_name, 200));
}
