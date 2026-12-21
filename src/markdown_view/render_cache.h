#ifndef FILE_MARKDOWN_RENDER_CACHE_H_
#define FILE_MARKDOWN_RENDER_CACHE_H_

#include <QString>

#include "markdown_types.h"

// Persistent render cache settings. An empty directory means
// QStandardPaths::CacheLocation + "/markdown-render".
struct RenderCacheConfig {
  bool enabled = false;
  QString root_directory;
  int max_entries = 0;
  qint64 max_bytes = 0;
};

// Settings for the root directory only, for operations on all kinds such as
// clearing. Limits are 0; enabled follows the options.
RenderCacheConfig MakeRenderCacheRootConfig(
    const MarkdownRenderContextOptions& options);

// Settings for one renderer. kind is "formula" or "mermaid"; anything else is
// disabled, so other caches cannot end up in these directories.
RenderCacheConfig MakeRenderCacheConfig(
    const MarkdownRenderContextOptions& options, const QString& kind);

QString RenderCacheRoot(const RenderCacheConfig& config);

// key = SHA-256(pipeline version + payload hash + Qt version + kind + variant +
// payload). Payloads are only hashed, not evaluated, so a new process can
// compute the key before its first lookup.
QString MakeRenderCacheKey(const QString& kind, const QString& payload,
                           const QString& variant);

// An entry is self-contained binary: 8-byte magic, layout_w/h and png_len (4
// bytes each, little endian), then the PNG. A wrong magic, including v1's
// base64 text, is a miss and deletes the file.
bool LoadRenderCacheEntry(const RenderCacheConfig& config, const QString& kind,
                          const QString& key, CachedImage* image);

// A null image (failed render) is not stored. QSaveFile replaces the file
// atomically; failures are only logged.
void StoreRenderCacheEntry(const RenderCacheConfig& config, const QString& kind,
                           const QString& key, const CachedImage& image);

// Deletes only this module's formula/ and mermaid/ subdirectories, not other
// files in the root.
void ClearRenderCacheDirectory(const RenderCacheConfig& config);

#endif  // FILE_MARKDOWN_RENDER_CACHE_H_
