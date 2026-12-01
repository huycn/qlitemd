#include "reading_history.h"

#include <QtGlobal>

ReadingHistory::ReadingHistory(int max_entries)
    : max_entries_(qMax(1, max_entries)) {}

void ReadingHistory::Push(const ReadingLocation& from) {
  if (from.path.isEmpty()) {
    return;
  }
  forward_.clear();
  // Clicking the same link twice should not need two Backs.
  if (!back_.isEmpty() && back_.last() == from) {
    return;
  }
  PushCapped(&back_, from, max_entries_);
}

std::optional<ReadingLocation> ReadingHistory::Back(
    const ReadingLocation& current) {
  if (back_.isEmpty()) {
    return std::nullopt;
  }
  const ReadingLocation target = back_.takeLast();
  if (!current.path.isEmpty()) {
    PushCapped(&forward_, current, max_entries_);
  }
  return target;
}

std::optional<ReadingLocation> ReadingHistory::Forward(
    const ReadingLocation& current) {
  if (forward_.isEmpty()) {
    return std::nullopt;
  }
  const ReadingLocation target = forward_.takeLast();
  if (!current.path.isEmpty()) {
    PushCapped(&back_, current, max_entries_);
  }
  return target;
}

void ReadingHistory::Clear() {
  back_.clear();
  forward_.clear();
}

void ReadingHistory::PushCapped(QVector<ReadingLocation>* stack,
                                const ReadingLocation& location,
                                int max_entries) {
  stack->append(location);
  if (stack->size() > max_entries) {
    stack->remove(0, stack->size() - max_entries);
  }
}
