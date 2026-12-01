#ifndef FILE_APPS_QT_MD_LITEVIEWER_READING_HISTORY_H_
#define FILE_APPS_QT_MD_LITEVIEWER_READING_HISTORY_H_

#include <optional>

#include <QString>
#include <QVector>

// A place in a document: the file and the vertical scroll position.
struct ReadingLocation {
  QString path;
  int scroll = 0;

  bool operator==(const ReadingLocation& other) const {
    return path == other.path && scroll == other.scroll;
  }
  bool operator!=(const ReadingLocation& other) const {
    return !(*this == other);
  }
};

// Back/forward stacks of one window, like a browser's. The window records
// where the reader was before each navigation (a link, a heading in the
// outline, opening another file); Back and Forward then hand back the place
// to return to and remember where the reader is now.
class ReadingHistory {
 public:
  static constexpr int kDefaultMaxEntries = 100;

  explicit ReadingHistory(int max_entries = kDefaultMaxEntries);

  // The reader is about to leave |from|. Clears the forward stack, as a new
  // navigation does in a browser. Empty paths (no document) are ignored.
  void Push(const ReadingLocation& from);
  bool CanGoBack() const { return !back_.isEmpty(); }
  bool CanGoForward() const { return !forward_.isEmpty(); }
  // Where to go, with |current| moved to the opposite stack; nullopt when
  // there is nothing to go to.
  std::optional<ReadingLocation> Back(const ReadingLocation& current);
  std::optional<ReadingLocation> Forward(const ReadingLocation& current);
  void Clear();

  int back_size() const { return back_.size(); }
  int forward_size() const { return forward_.size(); }

 private:
  static void PushCapped(QVector<ReadingLocation>* stack,
                         const ReadingLocation& location, int max_entries);

  int max_entries_;
  // Most recent last.
  QVector<ReadingLocation> back_;
  QVector<ReadingLocation> forward_;
};

#endif  // FILE_APPS_QT_MD_LITEVIEWER_READING_HISTORY_H_
