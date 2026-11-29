#include "link_target.h"

#include <QFileInfo>

#include "document_files.h"

namespace {

QUrl DirectoryUrl(const QString& file) {
  return QUrl::fromLocalFile(QFileInfo(file).absolutePath() + QLatin1Char('/'));
}

}  // namespace

LinkTarget ClassifyLink(const QUrl& url, const QString& current_file) {
  LinkTarget target;
  const QString scheme = url.scheme().toLower();
  if (scheme == QLatin1String("http") || scheme == QLatin1String("https") ||
      scheme == QLatin1String("mailto")) {
    target.action = LinkAction::kOpenExternal;
    target.url = url;
    return target;
  }

  // The renderer normally hands over URLs already resolved against the
  // document's directory; resolve here too so relative input behaves alike.
  QUrl resolved = url;
  if (url.isRelative() && !current_file.isEmpty()) {
    resolved = DirectoryUrl(current_file).resolved(url);
  }
  const QString anchor = resolved.fragment();
  const QUrl without_fragment = resolved.adjusted(QUrl::RemoveFragment);

  if (!current_file.isEmpty() && !anchor.isEmpty()) {
    // "#x" resolves to the document's directory URL, not to the file itself.
    const bool same_document = without_fragment.isEmpty() ||
                               without_fragment == DirectoryUrl(current_file) ||
                               (without_fragment.isLocalFile() &&
                                NormalizePath(without_fragment.toLocalFile()) ==
                                    NormalizePath(current_file));
    if (same_document) {
      target.action = LinkAction::kScrollToAnchor;
      target.anchor = anchor;
      return target;
    }
  }

  if (without_fragment.isLocalFile()) {
    const QString path = NormalizePath(without_fragment.toLocalFile());
    if (IsMarkdownFile(path)) {
      target.action = LinkAction::kOpenMarkdown;
      target.path = path;
      target.anchor = anchor;
      return target;
    }
  }
  return target;
}
