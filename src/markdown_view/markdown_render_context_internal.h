#ifndef FILE_MARKDOWN_MARKDOWN_RENDER_CONTEXT_INTERNAL_H_
#define FILE_MARKDOWN_MARKDOWN_RENDER_CONTEXT_INTERNAL_H_

#include "markdown_render_context.h"

// Context state for the widget, which updates the counters directly.
struct MarkdownRenderContextState {
  MarkdownRenderContextOptions options;
  MarkdownContextStatus highlight_stats;
  MarkdownContextStatus formula_stats;
  MarkdownContextStatus mermaid_stats;
  MarkdownContextStatus image_stats;
};

struct MarkdownRenderContextAccess {
  static MarkdownRenderContextState& State(MarkdownRenderContext& context);
};

#endif  // FILE_MARKDOWN_MARKDOWN_RENDER_CONTEXT_INTERNAL_H_
