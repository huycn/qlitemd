#include "handoff_message.h"

#include <QDir>
#include <QtEndian>

#include <gtest/gtest.h>

#include "document_files.h"

namespace {

QString P(const QString& relative) {
  return NormalizePath(QDir::rootPath() + relative);
}

HandoffMessage Sample() {
  HandoffMessage message;
  message.cwd = P(QStringLiteral("work"));
  message.files =
      QStringList({QStringLiteral("a.md"), P(QStringLiteral("docs/b c.md")),
                   QStringLiteral("文档.md")});
  message.activation_token = QStringLiteral("token-123");
  return message;
}

// A frame around an arbitrary payload.
QByteArray Frame(const QByteArray& payload) {
  QByteArray frame(4, '\0');
  qToBigEndian(static_cast<quint32>(payload.size()), frame.data());
  return frame + payload;
}

}  // namespace

TEST(HandoffMessage, RoundTrip) {
  const HandoffMessage sent = Sample();
  HandoffMessage received;
  ASSERT_EQ(DecodeHandoff(EncodeHandoff(sent), &received),
            HandoffDecodeStatus::kOk);
  EXPECT_EQ(received.cwd, sent.cwd);
  EXPECT_EQ(received.files, sent.files);
  EXPECT_EQ(received.activation_token, sent.activation_token);
}

TEST(HandoffMessage, EmptyFileListRoundTrips) {
  HandoffMessage received;
  received.files = QStringList({QStringLiteral("stale")});
  ASSERT_EQ(DecodeHandoff(EncodeHandoff(HandoffMessage()), &received),
            HandoffDecodeStatus::kOk);
  EXPECT_TRUE(received.files.isEmpty());
}

TEST(HandoffMessage, EveryPrefixIsIncomplete) {
  const QByteArray frame = EncodeHandoff(Sample());
  for (int size = 0; size < frame.size(); ++size) {
    EXPECT_EQ(DecodeHandoff(frame.left(size), nullptr),
              HandoffDecodeStatus::kIncomplete)
        << size;
  }
}

TEST(HandoffMessage, RejectsTrailingBytes) {
  EXPECT_EQ(DecodeHandoff(EncodeHandoff(Sample()) + 'x', nullptr),
            HandoffDecodeStatus::kInvalid);
}

TEST(HandoffMessage, RejectsOversizedLength) {
  QByteArray header(4, '\0');
  qToBigEndian(static_cast<quint32>(kHandoffMaxPayloadBytes + 1),
               header.data());
  EXPECT_EQ(DecodeHandoff(header, nullptr), HandoffDecodeStatus::kInvalid);
}

TEST(HandoffMessage, RejectsBadPayloads) {
  const QList<QByteArray> payloads = {
      "not json",
      "[1,2]",
      R"({"cwd":"/","files":[]})",                     // no version
      R"({"v":2,"cwd":"/","files":[]})",               // future version
      R"({"v":1,"files":[]})",                         // no cwd
      R"({"v":1,"cwd":"/","files":"a.md"})",           // files not a list
      R"({"v":1,"cwd":"/","files":["a.md",3]})",       // non-string file
      R"({"v":1,"cwd":"/","files":[],"token":false})"  // bad token
  };
  for (const QByteArray& payload : payloads) {
    HandoffMessage untouched;
    untouched.cwd = QStringLiteral("keep");
    EXPECT_EQ(DecodeHandoff(Frame(payload), &untouched),
              HandoffDecodeStatus::kInvalid)
        << payload.constData();
    EXPECT_EQ(untouched.cwd, QStringLiteral("keep"));
  }
}

TEST(HandoffMessage, TokenIsOptional) {
  HandoffMessage received;
  ASSERT_EQ(
      DecodeHandoff(Frame(R"({"v":1,"cwd":"/","files":["a.md"]})"), &received),
      HandoffDecodeStatus::kOk);
  EXPECT_TRUE(received.activation_token.isEmpty());
}

TEST(HandoffMessage, ResolvePathsAgainstCwd) {
  HandoffMessage message;
  message.cwd = P(QStringLiteral("work"));
  message.files =
      QStringList({QStringLiteral("a.md"), QStringLiteral("../docs/./b.md"),
                   P(QStringLiteral("abs/c.md")), QString()});
  EXPECT_EQ(ResolveHandoffPaths(message),
            QStringList({P(QStringLiteral("work/a.md")),
                         P(QStringLiteral("docs/b.md")),
                         P(QStringLiteral("abs/c.md"))}));
}

TEST(HandoffMessage, ServerNameIsStablePerUser) {
  const QString name = InstanceServerName(QStringLiteral("/home/alice"));
  EXPECT_EQ(name, InstanceServerName(QStringLiteral("/home/alice")));
  EXPECT_NE(name, InstanceServerName(QStringLiteral("/home/bob")));
  EXPECT_TRUE(name.startsWith(QStringLiteral("qtmdview-")));
  EXPECT_EQ(name.size(), 9 + 16);
}
