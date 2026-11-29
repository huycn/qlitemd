#include "recent_files.h"

#include <QFileInfo>
#include <QtGlobal>

#include "document_files.h"

namespace {

// Windows file systems are case-insensitive; elsewhere case matters.
#ifdef Q_OS_WIN
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseInsensitive;
#else
constexpr Qt::CaseSensitivity kPathCase = Qt::CaseSensitive;
#endif

}  // namespace

RecentFiles::RecentFiles(int max_entries)
    : max_entries_(qMax(1, max_entries)) {}

void RecentFiles::Add(const QString& path) {
  const QString normalized = NormalizePath(path);
  if (normalized.isEmpty()) {
    return;
  }
  const int index = IndexOf(normalized);
  if (index >= 0) {
    entries_.removeAt(index);
  }
  entries_.prepend(normalized);
  while (entries_.size() > max_entries_) {
    entries_.removeLast();
  }
}

void RecentFiles::Remove(const QString& path) {
  const int index = IndexOf(NormalizePath(path));
  if (index >= 0) {
    entries_.removeAt(index);
  }
}

void RecentFiles::Clear() { entries_.clear(); }

void RecentFiles::SetEntries(const QStringList& entries) {
  entries_.clear();
  for (const QString& entry : entries) {
    const QString normalized = NormalizePath(entry);
    if (normalized.isEmpty() || IndexOf(normalized) >= 0) {
      continue;
    }
    entries_.append(normalized);
    if (entries_.size() == max_entries_) {
      break;
    }
  }
}

bool RecentFiles::DropMissing() {
  const int before = entries_.size();
  QStringList kept;
  for (const QString& entry : entries_) {
    if (QFileInfo(entry).isFile()) {
      kept.append(entry);
    }
  }
  entries_ = kept;
  return entries_.size() != before;
}

int RecentFiles::IndexOf(const QString& normalized) const {
  for (int i = 0; i < entries_.size(); ++i) {
    if (entries_[i].compare(normalized, kPathCase) == 0) {
      return i;
    }
  }
  return -1;
}
