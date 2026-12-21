#include "render_cache.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <QTemporaryDir>

#include <gtest/gtest.h>

#include "markdown_types.h"

// Persistent cache: keys follow the input; hits, damaged entries, disabling,
// eviction and clearing; round trip of binary entries. Always in temporary
// directories, never the user's real CacheLocation.
namespace {

RenderCacheConfig ConfigFor(const QString& root) {
  RenderCacheConfig config;
  config.enabled = true;
  config.root_directory = root;
  config.max_entries = 4;
  config.max_bytes = 1 << 20;
  return config;
}

QStringList CacheFiles(const QString& root, const QString& kind) {
  return QDir(QDir(root).filePath(kind)).entryList(QDir::Files);
}

// Any bytes will do, since the cache does not check the PNG.
const QByteArray kPng = QByteArrayLiteral("\x89PNG\r\n\x1a\n fake-bytes");

CachedImage SampleImage() {
  CachedImage image;
  image.png_bytes = kPng;
  image.layout_width = 13;
  image.layout_height = 7;
  return image;
}

}  // namespace

TEST(RenderCacheTest, KeyVariesWithInputs) {
  const QString base =
      MakeRenderCacheKey(QStringLiteral("formula"), QStringLiteral("x"),
                         QStringLiteral("D|#000000"));
  EXPECT_EQ(base.size(), 64);
  EXPECT_EQ(base,
            MakeRenderCacheKey(QStringLiteral("formula"), QStringLiteral("x"),
                               QStringLiteral("D|#000000")));
  // Another colour, display mode, renderer or source must give a new key.
  EXPECT_NE(base,
            MakeRenderCacheKey(QStringLiteral("formula"), QStringLiteral("x"),
                               QStringLiteral("I|#000000")));
  EXPECT_NE(base,
            MakeRenderCacheKey(QStringLiteral("formula"), QStringLiteral("y"),
                               QStringLiteral("D|#000000")));
  EXPECT_NE(base,
            MakeRenderCacheKey(QStringLiteral("mermaid"), QStringLiteral("x"),
                               QStringLiteral("D|#000000")));
}

TEST(RenderCacheTest, StoresAndLoadsEntry) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const RenderCacheConfig config = ConfigFor(dir.path());
  const QString key = MakeRenderCacheKey(
      QStringLiteral("formula"), QStringLiteral("x"), QStringLiteral("v"));

  StoreRenderCacheEntry(config, QStringLiteral("formula"), key, SampleImage());
  ASSERT_EQ(CacheFiles(dir.path(), QStringLiteral("formula")).size(), 1);
  // Entries are binary .bin files since v2; v1's .txt names went away with the
  // pipeline version.
  EXPECT_EQ(CacheFiles(dir.path(), QStringLiteral("formula")).at(0),
            key + QStringLiteral(".bin"));

  CachedImage loaded;
  EXPECT_TRUE(
      LoadRenderCacheEntry(config, QStringLiteral("formula"), key, &loaded));
  EXPECT_EQ(loaded.png_bytes, kPng);
  EXPECT_EQ(loaded.layout_width, 13);
  EXPECT_EQ(loaded.layout_height, 7);
}

TEST(RenderCacheTest, CorruptEntriesBecomeMissesAndAreRemoved) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const RenderCacheConfig config = ConfigFor(dir.path());
  const QString key = MakeRenderCacheKey(
      QStringLiteral("formula"), QStringLiteral("x"), QStringLiteral("v"));
  const QString path =
      QDir(QDir(dir.path()).filePath(QStringLiteral("formula")))
          .filePath(key + QStringLiteral(".bin"));
  ASSERT_TRUE(QDir().mkpath(QFileInfo(path).absolutePath()));

  // Wrong magic, including v1's base64 text entries.
  {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("<img src=\"data:image/png;base64,AA\">");
  }
  CachedImage loaded;
  EXPECT_FALSE(
      LoadRenderCacheEntry(config, QStringLiteral("formula"), key, &loaded));
  EXPECT_FALSE(QFile::exists(path));

  // Truncated: valid header, wrong PNG length.
  {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("QLITIMG1");
    const char ints[12] = {13, 0, 0, 0, 7, 0, 0, 0, 99, 0, 0, 0};
    file.write(ints, 12);
    file.write("short");
  }
  EXPECT_FALSE(
      LoadRenderCacheEntry(config, QStringLiteral("formula"), key, &loaded));
  EXPECT_FALSE(QFile::exists(path));

  // Invalid layout size.
  {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("QLITIMG1");
    const char ints[12] = {0, 0, 0, 0, 7, 0, 0, 0, 4, 0, 0, 0};
    file.write(ints, 12);
    file.write("abcd");
  }
  EXPECT_FALSE(
      LoadRenderCacheEntry(config, QStringLiteral("formula"), key, &loaded));
  EXPECT_FALSE(QFile::exists(path));

  // Empty file.
  {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  }
  EXPECT_FALSE(
      LoadRenderCacheEntry(config, QStringLiteral("formula"), key, &loaded));
  EXPECT_FALSE(QFile::exists(path));
}

TEST(RenderCacheTest, NullImageIsNeverStored) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const RenderCacheConfig config = ConfigFor(dir.path());
  StoreRenderCacheEntry(
      config, QStringLiteral("formula"),
      MakeRenderCacheKey(QStringLiteral("formula"), QStringLiteral("x"),
                         QStringLiteral("v")),
      CachedImage{});
  EXPECT_TRUE(CacheFiles(dir.path(), QStringLiteral("formula")).isEmpty());
}

TEST(RenderCacheTest, DisabledCacheSkipsDisk) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  RenderCacheConfig config = ConfigFor(dir.path());
  config.enabled = false;
  const QString key = MakeRenderCacheKey(
      QStringLiteral("formula"), QStringLiteral("x"), QStringLiteral("v"));
  StoreRenderCacheEntry(config, QStringLiteral("formula"), key, SampleImage());
  EXPECT_FALSE(
      QDir(QDir(dir.path()).filePath(QStringLiteral("formula"))).exists());

  CachedImage loaded;
  EXPECT_FALSE(
      LoadRenderCacheEntry(config, QStringLiteral("formula"), key, &loaded));
}

TEST(RenderCacheTest, PrunesDownToEightyPercent) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const RenderCacheConfig config = ConfigFor(dir.path());
  // max_entries = 4 checks after every write. Above the limit it deletes down
  // to 80%; later writes may reach the limit again but never exceed it.
  for (int i = 0; i < 8; ++i) {
    const QString key = MakeRenderCacheKey(
        QStringLiteral("formula"), QString::number(i), QStringLiteral("v"));
    StoreRenderCacheEntry(config, QStringLiteral("formula"), key,
                          SampleImage());
  }
  EXPECT_LE(CacheFiles(dir.path(), QStringLiteral("formula")).size(),
            config.max_entries);
}

TEST(RenderCacheTest, ConfigFollowsOptions) {
  MarkdownRenderContextOptions options;
  options.cache_directory = QStringLiteral("C:/cache-root");
  options.formula_cache_entries = 7;
  options.formula_cache_bytes = 1234;
  options.mermaid_cache_entries = 3;
  options.mermaid_cache_bytes = 4096;

  // Clearing covers all kinds, so it needs only the root directory.
  const RenderCacheConfig root_config = MakeRenderCacheRootConfig(options);
  EXPECT_TRUE(root_config.enabled);
  EXPECT_EQ(root_config.root_directory, options.cache_directory);

  const RenderCacheConfig formula =
      MakeRenderCacheConfig(options, QStringLiteral("formula"));
  EXPECT_TRUE(formula.enabled);
  EXPECT_EQ(formula.root_directory, options.cache_directory);
  EXPECT_EQ(formula.max_entries, 7);
  EXPECT_EQ(formula.max_bytes, 1234);

  const RenderCacheConfig mermaid =
      MakeRenderCacheConfig(options, QStringLiteral("mermaid"));
  EXPECT_EQ(mermaid.max_entries, 3);
  EXPECT_EQ(mermaid.max_bytes, 4096);

  options.persistent_cache_enabled = false;
  EXPECT_FALSE(
      MakeRenderCacheConfig(options, QStringLiteral("formula")).enabled);
  EXPECT_FALSE(MakeRenderCacheConfig(options, QStringLiteral("other")).enabled);
}

TEST(RenderCacheTest, ClearKeepsForeignFilesInExplicitDirectory) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  const RenderCacheConfig config = ConfigFor(dir.path());
  ASSERT_TRUE(
      QDir().mkpath(QDir(dir.path()).filePath(QStringLiteral("formula"))));
  ASSERT_TRUE(
      QDir().mkpath(QDir(dir.path()).filePath(QStringLiteral("mermaid"))));
  {
    QFile formula(QDir(dir.path()).filePath(QStringLiteral("formula/a.bin")));
    ASSERT_TRUE(formula.open(QIODevice::WriteOnly));
    formula.write("x");
  }
  {
    QFile mermaid(QDir(dir.path()).filePath(QStringLiteral("mermaid/b.bin")));
    ASSERT_TRUE(mermaid.open(QIODevice::WriteOnly));
    mermaid.write("x");
  }
  const QString foreign = QDir(dir.path()).filePath(QStringLiteral("keep.txt"));
  {
    QFile file(foreign);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    file.write("keep");
  }

  ClearRenderCacheDirectory(config);
  EXPECT_FALSE(
      QDir(QDir(dir.path()).filePath(QStringLiteral("formula"))).exists());
  EXPECT_FALSE(
      QDir(QDir(dir.path()).filePath(QStringLiteral("mermaid"))).exists());
  EXPECT_TRUE(QFile::exists(foreign)) << "an explicit directory may be shared";
}
