#ifndef FILE_MARKDOWN_RENDER_DIAGNOSTICS_H_
#define FILE_MARKDOWN_RENDER_DIAGNOSTICS_H_

#include <QByteArray>
#include <QLoggingCategory>
#include <QString>

#include "markdown_types.h"

Q_DECLARE_LOGGING_CATEGORY(lcMarkdownRender)

// Logs to qt.markdown.render when diagnostics.trace is set. The category is
// enabled once per process on first use; after that each call checks its own
// trace flag, so views do not affect each other.
void TraceRender(const MarkdownDiagnostics& diagnostics,
                 const QString& message);

// Writes an artifact. An empty diagnostics.dump_directory falls back to
// environment variables: MD_MARKDOWN_DUMP covers all artifacts, MD_MERMAID_DUMP
// only the mermaid/ subdirectory (as before, so setting it does not write
// document text to disk). The first write to a base directory creates
// <dir>/<yyyyMMdd-hhmmss>-<seq>/. name may contain a subdirectory (apply/,
// formula/, mermaid/) and must be unique. Safe to call from workers.
void DumpRenderArtifact(const MarkdownDiagnostics& diagnostics,
                        const QString& name, const QByteArray& data);

// Whether an artifact of this name would be written. Lets callers skip building
// the bytes when dumping is off; the directory prefix matters for
// MD_MERMAID_DUMP.
bool DumpEnabled(const MarkdownDiagnostics& diagnostics, const QString& name);

#endif  // FILE_MARKDOWN_RENDER_DIAGNOSTICS_H_
