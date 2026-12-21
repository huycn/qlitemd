#include <gtest/gtest.h>

#include "markdown_render_context.h"
#include "markdown_render_context_internal.h"

namespace {

TEST(RenderContextTest, StatusReportsCounters) {
  MarkdownRenderContext context;
  MarkdownRenderContextState& state =
      MarkdownRenderContextAccess::State(context);
  state.formula_stats.renders = 3;
  state.mermaid_stats.failures = 2;
  state.image_stats.image_cache_hits = 5;

  const MarkdownRendererStatus status = context.status();
  EXPECT_EQ(status.formula_context.renders, 3u);
  EXPECT_EQ(status.mermaid_context.failures, 2u);
  EXPECT_EQ(status.image_context.image_cache_hits, 5u);
}

TEST(RenderContextTest, ResetStatsKeepsOptions) {
  MarkdownRenderContext context;
  MarkdownRenderContextOptions options;
  options.formula_cache_entries = 9;
  options.mermaid_cache_entries = 4;
  context.SetOptions(options);
  MarkdownRenderContextAccess::State(context).formula_stats.renders = 3;

  context.ResetStats();
  EXPECT_EQ(context.status().formula_context.renders, 0u);
  EXPECT_EQ(context.options().formula_cache_entries, 9);
  EXPECT_EQ(context.options().mermaid_cache_entries, 4);
}

}  // namespace
