#include "reading_history.h"

#include <gtest/gtest.h>

namespace {

ReadingLocation At(const char* path, int scroll = 0) {
  ReadingLocation location;
  location.path = QString::fromLatin1(path);
  location.scroll = scroll;
  return location;
}

}  // namespace

TEST(ReadingHistory, StartsEmpty) {
  ReadingHistory history;
  EXPECT_FALSE(history.CanGoBack());
  EXPECT_FALSE(history.CanGoForward());
  EXPECT_FALSE(history.Back(At("a.md")).has_value());
  EXPECT_FALSE(history.Forward(At("a.md")).has_value());
}

TEST(ReadingHistory, BackAndForwardSwapThePlaces) {
  ReadingHistory history;
  history.Push(At("a.md", 10));  // a.md -> b.md
  history.Push(At("b.md", 20));  // b.md -> c.md

  EXPECT_EQ(history.Back(At("c.md", 30)), At("b.md", 20));
  EXPECT_EQ(history.Back(At("b.md", 25)), At("a.md", 10));
  EXPECT_FALSE(history.CanGoBack());
  // Forward returns to where Back left, including a scroll made meanwhile.
  EXPECT_EQ(history.Forward(At("a.md", 10)), At("b.md", 25));
  EXPECT_EQ(history.Forward(At("b.md", 25)), At("c.md", 30));
  EXPECT_FALSE(history.CanGoForward());
}

TEST(ReadingHistory, NewNavigationClearsForward) {
  ReadingHistory history;
  history.Push(At("a.md"));
  ASSERT_TRUE(history.Back(At("b.md")).has_value());
  ASSERT_TRUE(history.CanGoForward());
  history.Push(At("a.md", 5));
  EXPECT_FALSE(history.CanGoForward());
}

TEST(ReadingHistory, IgnoresEmptyPlacesAndRepeats) {
  ReadingHistory history;
  history.Push(At(""));
  EXPECT_FALSE(history.CanGoBack());
  history.Push(At("a.md", 7));
  history.Push(At("a.md", 7));
  EXPECT_EQ(history.back_size(), 1);
  // Going back from the welcome page (no document) remembers nothing.
  ASSERT_TRUE(history.Back(At("")).has_value());
  EXPECT_FALSE(history.CanGoForward());
}

TEST(ReadingHistory, OldestEntriesFallOff) {
  ReadingHistory history(3);
  for (int i = 0; i < 5; ++i) {
    history.Push(At("a.md", i));
  }
  EXPECT_EQ(history.back_size(), 3);
  EXPECT_EQ(history.Back(At("b.md")), At("a.md", 4));
  EXPECT_EQ(history.Back(At("a.md", 4)), At("a.md", 3));
  EXPECT_EQ(history.Back(At("a.md", 3)), At("a.md", 2));
  EXPECT_FALSE(history.CanGoBack());
}
