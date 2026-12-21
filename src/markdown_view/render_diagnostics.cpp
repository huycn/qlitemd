#include "render_diagnostics.h"

#include <mutex>

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>

Q_LOGGING_CATEGORY(lcMarkdownRender, "qt.markdown.render")

void TraceRender(const MarkdownDiagnostics& diagnostics,
                 const QString& message) {
  if (!diagnostics.trace) {
    return;
  }
  // The category is process-wide: enable it once and never turn it off with a
  // view, since another may still be tracing. Each call's trace flag decides.
  static std::once_flag category_once;
  std::call_once(category_once, [] {
    // The Q_LOGGING_CATEGORY accessor returns a const reference to a static
    // object; enabling its debug level is a proper use of setEnabled.
    const_cast<QLoggingCategory&>(lcMarkdownRender())
        .setEnabled(QtDebugMsg, true);
  });
  qCDebug(lcMarkdownRender) << message;
}

namespace {

QString EnsureRunDir(const QString& base_dir) {
  // Base directory to this process's run directory. Later ApplyDocument calls
  // reuse it; numbered file names avoid overwriting.
  static QHash<QString, QString> run_dirs;
  static int sequence = 0;
  static std::mutex mutex;
  const std::lock_guard<std::mutex> lock(mutex);
  const auto it = run_dirs.constFind(base_dir);
  if (it != run_dirs.constEnd()) {
    return *it;
  }
  const QString name =
      QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-hhmmss")) +
      QStringLiteral("-%1").arg(++sequence, 2, 10, QLatin1Char('0'));
  const QString dir = QDir(base_dir).filePath(name);
  if (!QDir().mkpath(dir)) {
    qWarning() << "markdown: cannot create dump directory" << dir;
    return {};
  }
  run_dirs.insert(base_dir, dir);
  return dir;
}

}  // namespace

bool DumpEnabled(const MarkdownDiagnostics& diagnostics, const QString& name) {
  if (!diagnostics.dump_directory.isEmpty()) {
    return true;
  }
  if (!qEnvironmentVariable("MD_MARKDOWN_DUMP").isEmpty()) {
    return true;
  }
  return name.startsWith(QLatin1String("mermaid/")) &&
         !qEnvironmentVariable("MD_MERMAID_DUMP").isEmpty();
}

void DumpRenderArtifact(const MarkdownDiagnostics& diagnostics,
                        const QString& name, const QByteArray& data) {
  QString base_dir = diagnostics.dump_directory;
  if (base_dir.isEmpty()) {
    // The new variable covers everything, including document text. The old
    // MD_MERMAID_DUMP stays limited to Mermaid artifacts, so that nobody who
    // has it set writes document text to disk by accident.
    base_dir = qEnvironmentVariable("MD_MARKDOWN_DUMP");
  }
  if (base_dir.isEmpty() && name.startsWith(QLatin1String("mermaid/"))) {
    base_dir = qEnvironmentVariable("MD_MERMAID_DUMP");
  }
  if (base_dir.isEmpty()) {
    return;
  }
  const QString run_dir = EnsureRunDir(base_dir);
  if (run_dir.isEmpty()) {
    return;
  }
  const QString path = run_dir + QLatin1Char('/') + name;
  if (!QDir().mkpath(QFileInfo(path).absolutePath())) {
    qWarning() << "markdown: cannot create artifact directory for" << path;
    return;
  }
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly)) {
    qWarning() << "markdown: cannot write artifact" << path;
    return;
  }
  file.write(data);
}
