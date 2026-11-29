#include "document_files.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>

bool IsMarkdownFile(const QString& path) {
  const QString suffix = QFileInfo(path).suffix().toLower();
  return suffix == QLatin1String("md") || suffix == QLatin1String("markdown") ||
         suffix == QLatin1String("mdown") || suffix == QLatin1String("mkd") ||
         suffix == QLatin1String("txt");
}

bool CheckReadable(const QString& path, QString* reason) {
  const QFileInfo info(path);
  QString why;
  if (!info.exists()) {
    why = QCoreApplication::translate("DocumentFiles", "file not found");
  } else if (!info.isFile()) {
    why = QCoreApplication::translate("DocumentFiles", "not a regular file");
  } else {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
      why = file.errorString();
    }
  }
  if (why.isEmpty()) {
    return true;
  }
  if (reason != nullptr) {
    *reason = why;
  }
  return false;
}

QString NormalizePath(const QString& path) {
  if (path.isEmpty()) {
    return {};
  }
  return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

QStringList MarkdownFilesOnly(const QStringList& paths) {
  QStringList result;
  for (const QString& path : paths) {
    if (IsMarkdownFile(path)) {
      result.append(path);
    }
  }
  return result;
}
