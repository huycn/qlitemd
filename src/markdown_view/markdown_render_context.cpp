#include "markdown_render_context.h"

#include "markdown_render_context_internal.h"

struct MarkdownRenderContext::Impl {
  MarkdownRenderContextState state;
};

MarkdownRenderContext::MarkdownRenderContext() : impl_(new Impl) {}

MarkdownRenderContext::~MarkdownRenderContext() = default;

void MarkdownRenderContext::SetOptions(
    const MarkdownRenderContextOptions& options) {
  impl_->state.options = options;
}

const MarkdownRenderContextOptions& MarkdownRenderContext::options() const {
  return impl_->state.options;
}

void MarkdownRenderContext::SetDiagnostics(
    const MarkdownDiagnostics& diagnostics) {
  impl_->state.options.diagnostics = diagnostics;
}

MarkdownDiagnostics MarkdownRenderContext::diagnostics() const {
  return impl_->state.options.diagnostics;
}

MarkdownRendererStatus MarkdownRenderContext::status() const {
  MarkdownRendererStatus status;
  status.highlight_context = impl_->state.highlight_stats;
  status.formula_context = impl_->state.formula_stats;
  status.mermaid_context = impl_->state.mermaid_stats;
  status.image_context = impl_->state.image_stats;
  return status;
}

void MarkdownRenderContext::ResetStats() {
  impl_->state.highlight_stats = MarkdownContextStatus();
  impl_->state.formula_stats = MarkdownContextStatus();
  impl_->state.mermaid_stats = MarkdownContextStatus();
  impl_->state.image_stats = MarkdownContextStatus();
}

MarkdownRenderContextState& MarkdownRenderContextAccess::State(
    MarkdownRenderContext& context) {
  return context.impl_->state;
}
