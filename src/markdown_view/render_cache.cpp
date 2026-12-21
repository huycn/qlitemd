#include "render_cache.h"

#include <algorithm>
#include <cstring>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStringList>
#include <QtEndian>

#include "md_bytecode.h"

namespace {

// Covers the C++ post-processing only: raise it when cleaning, inlining or
// painting changes. v2: entries hold a binary CachedImage instead of base64 tag
// text. v3: SVGs scale by target/intrinsic size, so pt-sized formulas are not
// cut off on the right.
constexpr int kRenderPipelineVersion = 3;

// Scan the directory once every N writes; with a small limit (tests), on every
// write.
int PruneCheckEvery(const RenderCacheConfig& config) {
  if (config.max_entries <= 0) {
    return 32;
  }
  return qBound(1, config.max_entries / 4, 32);
}

QHash<QString, int> g_writes_since_prune;

QString KindDirectory(const RenderCacheConfig& config, const QString& kind) {
  const QString root = RenderCacheRoot(config);
  if (root.isEmpty()) {
    return {};
  }
  return QDir(root).filePath(kind);
}

void PruneDirectory(const QString& directory, const RenderCacheConfig& config) {
  QFileInfoList files =
      QDir(directory).entryInfoList(QDir::Files, QDir::NoSort);
  if (files.isEmpty()) {
    return;
  }
  qint64 total_bytes = 0;
  for (const QFileInfo& info : files) {
    total_bytes += info.size();
  }
  const int target_entries =
      config.max_entries > 0 ? qMax(1, config.max_entries * 8 / 10) : 0;
  const qint64 target_bytes =
      config.max_bytes > 0 ? config.max_bytes * 8 / 10 : 0;
  const bool over_entries =
      config.max_entries > 0 && files.size() > config.max_entries;
  const bool over_bytes =
      config.max_bytes > 0 && total_bytes > config.max_bytes;
  if (!over_entries && !over_bytes) {
    return;
  }

  std::sort(files.begin(), files.end(),
            [](const QFileInfo& left, const QFileInfo& right) {
              return left.lastModified() < right.lastModified();
            });
  int remaining = files.size();
  for (const QFileInfo& info : files) {
    const bool entries_ok =
        config.max_entries <= 0 || remaining <= target_entries;
    const bool bytes_ok = config.max_bytes <= 0 || total_bytes <= target_bytes;
    if (entries_ok && bytes_ok) {
      break;
    }
    if (QFile::remove(info.absoluteFilePath())) {
      --remaining;
      total_bytes -= info.size();
    }
  }
}

QByteArray PayloadHash(const QString& kind) {
  static QHash<QString, QByteArray> cache;
  const auto cached = cache.constFind(kind);
  if (cached != cache.constEnd()) {
    return *cached;
  }

  // Hashes the bytecode arrays from qjsc, which is what actually runs. Names
  // are hashed too, so adding or reordering payloads changes the key.
  struct BytecodePayload {
    const char* name;
    const uint8_t* data;
    uint32_t size;
  };
  // Either engine may be chosen at run time, so the JS payloads are always part
  // of the hash. Native engine versions are in the render keys.
  QList<BytecodePayload> payloads;
  if (kind == QLatin1String("formula")) {
    payloads << BytecodePayload{"mathjax-svg.min.js", md_mj, md_mj_size};
  } else if (kind == QLatin1String("mermaid")) {
    payloads << BytecodePayload{"path_bbox.js", md_pb, md_pb_size}
             << BytecodePayload{"dom_shim.js", md_ds, md_ds_size}
             << BytecodePayload{"mermaid.js", md_mm, md_mm_size};
  }
  QCryptographicHash hash(QCryptographicHash::Sha256);
  for (const BytecodePayload& payload : payloads) {
    // fromRawData avoids a copy; the QByteArray overload is not deprecated
    // in either Qt 5.12 or Qt 6.
    hash.addData(QByteArray::fromRawData(
        payload.name, static_cast<int>(strlen(payload.name))));
    hash.addData(
        QByteArray::fromRawData(reinterpret_cast<const char*>(payload.data),
                                static_cast<int>(payload.size)));
  }
  const QByteArray result = hash.result();
  cache.insert(kind, result);
  return result;
}

}  // namespace

RenderCacheConfig MakeRenderCacheRootConfig(
    const MarkdownRenderContextOptions& options) {
  RenderCacheConfig config;
  config.enabled = options.persistent_cache_enabled;
  config.root_directory = options.cache_directory;
  return config;
}

RenderCacheConfig MakeRenderCacheConfig(
    const MarkdownRenderContextOptions& options, const QString& kind) {
  RenderCacheConfig config = MakeRenderCacheRootConfig(options);
  if (kind == QLatin1String("formula")) {
    config.max_entries = options.formula_cache_entries;
    config.max_bytes = options.formula_cache_bytes;
  } else if (kind == QLatin1String("mermaid")) {
    config.max_entries = options.mermaid_cache_entries;
    config.max_bytes = options.mermaid_cache_bytes;
  } else {
    config.enabled = false;
  }
  return config;
}

QString RenderCacheRoot(const RenderCacheConfig& config) {
  if (!config.root_directory.isEmpty()) {
    return config.root_directory;
  }
  const QString location =
      QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
  if (location.isEmpty()) {
    return {};
  }
  return QDir(location).filePath(QStringLiteral("markdown-render"));
}

QString MakeRenderCacheKey(const QString& kind, const QString& payload,
                           const QString& variant) {
  QCryptographicHash hash(QCryptographicHash::Sha256);
  hash.addData(QByteArray::number(kRenderPipelineVersion));
  hash.addData(PayloadHash(kind));
  hash.addData(QByteArray(QT_VERSION_STR));
  hash.addData(kind.toUtf8());
  hash.addData(variant.toUtf8());
  hash.addData(payload.toUtf8());
  return QString::fromLatin1(hash.result().toHex());
}

namespace {

// Entry layout: magic[8] + layout_w[i32le] + layout_h[i32le] + png_len[i32le] +
// PNG bytes. Self-contained, no side file.
constexpr char kImageMagic[8] = {'Q', 'L', 'I', 'T', 'I', 'M', 'G', '1'};
constexpr int kImageHeaderSize = 8 + 3 * 4;

void AppendInt32(QByteArray* out, qint32 value) {
  char raw[4];
  qToLittleEndian(value, raw);
  out->append(raw, 4);
}

qint32 ReadInt32(const char* data) { return qFromLittleEndian<qint32>(data); }

}  // namespace

bool LoadRenderCacheEntry(const RenderCacheConfig& config, const QString& kind,
                          const QString& key, CachedImage* image) {
  if (!config.enabled || image == nullptr) {
    return false;
  }
  const QString directory = KindDirectory(config, kind);
  if (directory.isEmpty()) {
    return false;
  }
  const QString path = QDir(directory).filePath(key + QStringLiteral(".bin"));
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return false;
  }
  const qint64 size = file.size();
  // An empty or oversized file, a wrong magic or a wrong length is a miss.
  // Delete it so the next write replaces it; old v1 .txt entries disappear this
  // way.
  const bool bad_size = size <= kImageHeaderSize ||
                        (config.max_bytes > 0 && size > config.max_bytes);
  const QByteArray data = bad_size ? QByteArray() : file.readAll();
  if (bad_size || std::memcmp(data.constData(), kImageMagic, 8) != 0) {
    file.close();
    QFile::remove(path);
    return false;
  }
  const qint32 width = ReadInt32(data.constData() + 8);
  const qint32 height = ReadInt32(data.constData() + 12);
  const qint32 png_len = ReadInt32(data.constData() + 16);
  if (width < 1 || height < 1 || png_len < 1 ||
      qint64(png_len) != size - kImageHeaderSize) {
    file.close();
    QFile::remove(path);
    return false;
  }
  image->png_bytes = data.mid(kImageHeaderSize, png_len);
  image->layout_width = width;
  image->layout_height = height;
  return true;
}

void StoreRenderCacheEntry(const RenderCacheConfig& config, const QString& kind,
                           const QString& key, const CachedImage& image) {
  if (!config.enabled || image.isNull()) {
    return;
  }
  const QString directory = KindDirectory(config, kind);
  if (directory.isEmpty() || !QDir().mkpath(directory)) {
    qWarning() << "markdown: cannot create render cache directory" << directory;
    return;
  }
  QByteArray data;
  data.reserve(kImageHeaderSize + image.png_bytes.size());
  data.append(kImageMagic, 8);
  AppendInt32(&data, image.layout_width);
  AppendInt32(&data, image.layout_height);
  AppendInt32(&data, static_cast<qint32>(image.png_bytes.size()));
  data.append(image.png_bytes);
  QSaveFile file(QDir(directory).filePath(key + QStringLiteral(".bin")));
  if (!file.open(QIODevice::WriteOnly)) {
    qWarning() << "markdown: cannot write render cache entry";
    return;
  }
  if (file.write(data) != data.size() || !file.commit()) {
    qWarning() << "markdown: render cache commit failed";
    return;
  }

  int& writes = g_writes_since_prune[directory];
  ++writes;
  if (writes >= PruneCheckEvery(config)) {
    writes = 0;
    PruneDirectory(directory, config);
  }
}

void ClearRenderCacheDirectory(const RenderCacheConfig& config) {
  const QString root = RenderCacheRoot(config);
  if (root.isEmpty()) {
    return;
  }
  // Only clear this module's two subdirectories. The default root is ours, but
  // an empty one does no harm; an explicit directory may be shared by the host
  // and must not be deleted as a whole.
  const QDir root_dir(root);
  for (const char* kind : {"formula", "mermaid"}) {
    QDir(root_dir.filePath(QLatin1String(kind))).removeRecursively();
  }
  g_writes_since_prune.clear();
}
