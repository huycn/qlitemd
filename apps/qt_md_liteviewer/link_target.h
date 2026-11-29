#ifndef FILE_APPS_QT_MD_LITEVIEWER_LINK_TARGET_H_
#define FILE_APPS_QT_MD_LITEVIEWER_LINK_TARGET_H_

#include <QString>
#include <QUrl>

enum class LinkAction {
  kIgnore,          // unsupported scheme or file type
  kScrollToAnchor,  // fragment inside the current document
  kOpenMarkdown,    // another Markdown file, opened in the same window
  kOpenExternal,    // http(s)/mailto, handed to the desktop
};

struct LinkTarget {
  LinkAction action = LinkAction::kIgnore;
  QString path;    // kOpenMarkdown: absolute file path
  QString anchor;  // kScrollToAnchor / kOpenMarkdown: fragment, may be empty
  QUrl url;        // kOpenExternal: URL to open
};

// Decides what a clicked link should do. |current_file| is the document the
// link came from (empty when nothing is open); relative URLs resolve against
// its directory.
LinkTarget ClassifyLink(const QUrl& url, const QString& current_file);

#endif  // FILE_APPS_QT_MD_LITEVIEWER_LINK_TARGET_H_
