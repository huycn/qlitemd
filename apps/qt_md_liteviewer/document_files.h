#ifndef FILE_APPS_QT_MD_LITEVIEWER_DOCUMENT_FILES_H_
#define FILE_APPS_QT_MD_LITEVIEWER_DOCUMENT_FILES_H_

#include <QString>
#include <QStringList>

// True for extensions qtmdview opens itself (case-insensitive).
bool IsMarkdownFile(const QString& path);

// Checks that |path| is an existing, readable regular file. On failure,
// writes a short user-facing reason to |reason| when it is non-null.
// MarkdownView::LoadFile clears the current document when it fails, so
// callers check first to keep the previous document on screen.
bool CheckReadable(const QString& path, QString* reason);

// Absolute, cleaned path used as the identity of a document.
QString NormalizePath(const QString& path);

// Keeps the paths that IsMarkdownFile() accepts, in order.
QStringList MarkdownFilesOnly(const QStringList& paths);

#endif  // FILE_APPS_QT_MD_LITEVIEWER_DOCUMENT_FILES_H_
