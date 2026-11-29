#include "recent_files.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "document_files.h"

namespace {

// Absolute path under the file-system root, so tests pass on Windows too.
QString P(const QString& relative) {
  return NormalizePath(QDir::rootPath() + relative);
}

QString Touch(const QTemporaryDir& dir, const QString& name) {
  const QString path = dir.filePath(name);
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly)) {
    return {};
  }
  return NormalizePath(path);
}

}  // namespace

TEST(RecentFiles, AddPutsNewestFirstWithoutDuplicates) {
  RecentFiles recent;
  recent.Add(P(QStringLiteral("docs/a.md")));
  recent.Add(P(QStringLiteral("docs/b.md")));
  recent.Add(P(QStringLiteral("docs/a.md")));
  EXPECT_EQ(recent.entries(), QStringList({P(QStringLiteral("docs/a.md")),
                                           P(QStringLiteral("docs/b.md"))}));
}

TEST(RecentFiles, AddNormalizesPaths) {
  RecentFiles recent;
  recent.Add(QDir::rootPath() + QStringLiteral("docs/./sub/../a.md"));
  recent.Add(P(QStringLiteral("docs/a.md")));
  EXPECT_EQ(recent.entries(), QStringList({P(QStringLiteral("docs/a.md"))}));
}

TEST(RecentFiles, AddDropsOldestBeyondCap) {
  RecentFiles recent(3);
  for (int i = 0; i < 5; ++i) {
    recent.Add(P(QStringLiteral("docs/%1.md").arg(i)));
  }
  EXPECT_EQ(recent.entries(), QStringList({P(QStringLiteral("docs/4.md")),
                                           P(QStringLiteral("docs/3.md")),
                                           P(QStringLiteral("docs/2.md"))}));
}

TEST(RecentFiles, AddIgnoresEmptyPath) {
  RecentFiles recent;
  recent.Add(QString());
  EXPECT_TRUE(recent.entries().isEmpty());
}

TEST(RecentFiles, SetEntriesDedupesAndCaps) {
  RecentFiles recent(2);
  recent.SetEntries({P(QStringLiteral("a.md")), P(QStringLiteral("a.md")),
                     QString(), P(QStringLiteral("b.md")),
                     P(QStringLiteral("c.md"))});
  EXPECT_EQ(recent.entries(), QStringList({P(QStringLiteral("a.md")),
                                           P(QStringLiteral("b.md"))}));
}

TEST(RecentFiles, RemoveAndClear) {
  RecentFiles recent;
  recent.Add(P(QStringLiteral("a.md")));
  recent.Add(P(QStringLiteral("b.md")));
  recent.Remove(P(QStringLiteral("a.md")));
  EXPECT_EQ(recent.entries(), QStringList({P(QStringLiteral("b.md"))}));
  recent.Remove(P(QStringLiteral("not-there.md")));
  EXPECT_EQ(recent.entries().size(), 1);
  recent.Clear();
  EXPECT_TRUE(recent.entries().isEmpty());
}

TEST(RecentFiles, DropMissingKeepsExistingFilesInOrder) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const QString first = Touch(dir, QStringLiteral("first.md"));
  const QString second = Touch(dir, QStringLiteral("second.md"));
  RecentFiles recent;
  recent.SetEntries({first, dir.filePath(QStringLiteral("gone.md")), second});
  EXPECT_TRUE(recent.DropMissing());
  EXPECT_EQ(recent.entries(), QStringList({first, second}));
  EXPECT_FALSE(recent.DropMissing());
}

TEST(RecentFiles, DropMissingRemovesDirectories) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  RecentFiles recent;
  recent.SetEntries({dir.path()});
  EXPECT_TRUE(recent.DropMissing());
  EXPECT_TRUE(recent.entries().isEmpty());
}
