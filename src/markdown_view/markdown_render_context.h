#ifndef FILE_MARKDOWN_MARKDOWN_RENDER_CONTEXT_H_
#define FILE_MARKDOWN_MARKDOWN_RENDER_CONTEXT_H_

#include <memory>

#include "markdown_types.h"

// Render options and counters, one per MarkdownView. GUI thread only.
class MarkdownRenderContext {
 public:
  MarkdownRenderContext();
  ~MarkdownRenderContext();
  MarkdownRenderContext(const MarkdownRenderContext&) = delete;
  MarkdownRenderContext& operator=(const MarkdownRenderContext&) = delete;

  void SetOptions(const MarkdownRenderContextOptions& options);
  const MarkdownRenderContextOptions& options() const;
  void SetDiagnostics(const MarkdownDiagnostics& diagnostics);
  MarkdownDiagnostics diagnostics() const;
  // The counters. MarkdownView::renderer_status() adds the engine flags.
  MarkdownRendererStatus status() const;
  void ResetStats();

 private:
  friend struct MarkdownRenderContextAccess;
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

#endif  // FILE_MARKDOWN_MARKDOWN_RENDER_CONTEXT_H_
