#include "outline_tree.h"

#include <gtest/gtest.h>

TEST(OutlineTree, NestsByLevel) {
  EXPECT_EQ(OutlineParents({1, 2, 2, 3, 1, 2}),
            QVector<int>({-1, 0, 0, 2, -1, 4}));
}

TEST(OutlineTree, SkippedLevelsNestUnderTheNearestShallowerHeading) {
  // h1, h3, h2: the h2 closes the h3 and sits under the h1.
  EXPECT_EQ(OutlineParents({1, 3, 2}), QVector<int>({-1, 0, 0}));
}

TEST(OutlineTree, DocumentsStartingDeeperGetRootsAtThatLevel) {
  EXPECT_EQ(OutlineParents({2, 3, 2, 1, 2}), QVector<int>({-1, 0, -1, -1, 3}));
}

TEST(OutlineTree, EmptyAndFlat) {
  EXPECT_TRUE(OutlineParents({}).isEmpty());
  EXPECT_EQ(OutlineParents({2, 2, 2}), QVector<int>({-1, -1, -1}));
}
