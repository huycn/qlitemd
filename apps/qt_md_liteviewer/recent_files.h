#ifndef FILE_APPS_QT_MD_LITEVIEWER_RECENT_FILES_H_
#define FILE_APPS_QT_MD_LITEVIEWER_RECENT_FILES_H_

#include <QString>
#include <QStringList>

// Most-recently-used document list, newest first. Pure logic: persistence
// and menus live in LiteViewerApp / LiteViewerWindow.
class RecentFiles {
 public:
  static constexpr int kDefaultMaxEntries = 10;

  explicit RecentFiles(int max_entries = kDefaultMaxEntries);

  // Moves |path| to the front; the list never holds the same file twice.
  void Add(const QString& path);
  void Remove(const QString& path);
  void Clear();
  // Replaces the list (e.g. from settings), keeping the first occurrence of
  // each file and at most max_entries() items.
  void SetEntries(const QStringList& entries);
  // Removes entries whose file no longer exists. Returns true if any went.
  bool DropMissing();

  const QStringList& entries() const { return entries_; }
  int max_entries() const { return max_entries_; }

 private:
  int IndexOf(const QString& normalized) const;

  int max_entries_;
  QStringList entries_;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_RECENT_FILES_H_
