#include "document_files.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <gtest/gtest.h>

TEST(DocumentFiles, MarkdownExtensionsAreCaseInsensitive) {
  for (const QString& path :
       {QStringLiteral("a.md"), QStringLiteral("a.MD"),
        QStringLiteral("a.markdown"), QStringLiteral("a.mdown"),
        QStringLiteral("a.mkd"), QStringLiteral("notes.txt")}) {
    EXPECT_TRUE(IsMarkdownFile(path)) << path.toStdString();
  }
  for (const QString& path :
       {QStringLiteral("a.pdf"), QStringLiteral("a.md.bak"),
        QStringLiteral("md"), QStringLiteral("")}) {
    EXPECT_FALSE(IsMarkdownFile(path)) << path.toStdString();
  }
}

TEST(DocumentFiles, MarkdownFilesOnlyKeepsOrder) {
  EXPECT_EQ(MarkdownFilesOnly({QStringLiteral("b.md"), QStringLiteral("x.png"),
                               QStringLiteral("a.txt")}),
            QStringList({QStringLiteral("b.md"), QStringLiteral("a.txt")}));
}

TEST(DocumentFiles, CheckReadable) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString path = dir.filePath(QStringLiteral("a.md"));
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  file.close();

  QString reason;
  EXPECT_TRUE(CheckReadable(path, &reason));
  EXPECT_TRUE(reason.isEmpty());

  EXPECT_FALSE(
      CheckReadable(dir.filePath(QStringLiteral("missing.md")), &reason));
  EXPECT_FALSE(reason.isEmpty());

  reason.clear();
  EXPECT_FALSE(CheckReadable(dir.path(), &reason));
  EXPECT_FALSE(reason.isEmpty());

  EXPECT_FALSE(CheckReadable(dir.filePath(QStringLiteral("x.md")), nullptr));
}

TEST(DocumentFiles, NormalizePathIsAbsoluteAndClean) {
  EXPECT_TRUE(NormalizePath(QString()).isEmpty());
  const QString root = QDir::rootPath();
  EXPECT_EQ(NormalizePath(root + QStringLiteral("a/./b/../c.md")),
            root + QStringLiteral("a/c.md"));
}
