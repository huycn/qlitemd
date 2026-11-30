#include "window_placement.h"

#include <gtest/gtest.h>

namespace {

const QRect kScreen(0, 0, 1920, 1080);
const QSize kSize(900, 700);

}  // namespace

TEST(WindowPlacement, CascadesByStep) {
  EXPECT_EQ(CascadePosition(QRect(QPoint(100, 50), kSize), kSize, kScreen),
            QPoint(100 + kCascadeStep, 50 + kCascadeStep));
}

TEST(WindowPlacement, StartsOverWhenLeavingTheScreen) {
  EXPECT_EQ(CascadePosition(QRect(QPoint(1000, 50), kSize), kSize, kScreen),
            kScreen.topLeft());
  EXPECT_EQ(CascadePosition(QRect(QPoint(10, 370), kSize), kSize, kScreen),
            kScreen.topLeft());
}

TEST(WindowPlacement, StartsOverAtTheAvailableAreaOfASecondScreen) {
  const QRect right(1920, 40, 1920, 1040);
  EXPECT_EQ(CascadePosition(QRect(QPoint(3000, 500), kSize), kSize, right),
            right.topLeft());
}

TEST(WindowPlacement, NoScreenMeansPlainCascade) {
  EXPECT_EQ(CascadePosition(QRect(QPoint(5000, 5000), kSize), kSize, QRect()),
            QPoint(5000 + kCascadeStep, 5000 + kCascadeStep));
}
