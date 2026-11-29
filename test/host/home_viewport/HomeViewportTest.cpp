#include <gtest/gtest.h>

#include "booksync/ui/CompactGrid.h"
using namespace booksync;
namespace {
CompactGrid grid(uint8_t cols = 2, uint8_t rows = 6) {
  return CompactGrid::forHomePanel(480, 800, 3, 3, 3, 3, cols, rows);
}
WidgetCell tile(const CompactGrid& value, uint8_t x, uint8_t y, uint8_t w, uint8_t h) {
  return value.compactTile({WidgetKind::Browse, WindowSource::Unknown, x, y, w, h});
}
void expectBox(WidgetCell value, int x, int y, int width, int height) {
  EXPECT_EQ(value.x, x);
  EXPECT_EQ(value.y, y);
  EXPECT_EQ(value.width, width);
  EXPECT_EQ(value.height, height);
}
}  // namespace
TEST(HomeViewport, ApprovedMainHalfCardUsesPhysicalViewport) { expectBox(tile(grid(), 0, 0, 1, 1), 12, 70, 224, 108); }
TEST(HomeViewport, ApprovedSecondColumnKeepsEightPixelGutter) {
  expectBox(tile(grid(), 1, 0, 1, 1), 244, 70, 224, 108);
}
TEST(HomeViewport, ApprovedWideCardUsesPhysicalViewport) { expectBox(tile(grid(), 0, 0, 2, 1), 12, 70, 456, 108); }
TEST(HomeViewport, ApprovedLargerCardIncludesOneInternalGutter) {
  expectBox(tile(grid(), 0, 0, 2, 2), 12, 70, 456, 224);
}
TEST(HomeViewport, SixthRowEndsBeforeSingleReservedFooter) { expectBox(tile(grid(), 0, 5, 2, 1), 12, 650, 456, 108); }
TEST(HomeViewport, StatusInkClearsTheFocusedFirstTile) {
  EXPECT_EQ(CompactGrid::statusTextTop(48, 18, 9), 46);
  EXPECT_EQ(CompactGrid::statusTextTop(40, 20, 9), 40);
}
TEST(HomeViewport, NoBezelAndSmallBezelHaveSameApprovedFootprints) {
  expectBox(tile(CompactGrid::forHomePanel(480, 800, 0, 0, 0, 0), 0, 0, 2, 1), 12, 70, 456, 108);
}
TEST(HomeViewport, WiderBezelStillClipsEveryCardInsideUsableBounds) {
  const auto value = CompactGrid::forHomePanel(480, 800, 24, 24, 60, 20);
  const auto first = tile(value, 0, 0, 2, 1), last = tile(value, 1, 5, 1, 1);
  EXPECT_EQ(first.x, 20);
  EXPECT_EQ(first.width, 436);
  EXPECT_GE(first.y, 24);
  EXPECT_LE(last.x + last.width, 456);
  EXPECT_LE(last.y + last.height, 740);
}
TEST(HomeViewport, CustomGridRetainsTheSharedIntegerStep) {
  expectBox(tile(grid(2, 7), 0, 0, 2, 1), 12, 70, 456, 91);
  expectBox(tile(grid(2, 7), 0, 3, 2, 1), 12, 367, 456, 91);
}
TEST(HomeViewport, LandscapeUsesRendererDimensions) {
  expectBox(tile(CompactGrid::forHomePanel(800, 480, 3, 3, 3, 3), 0, 0, 2, 1), 12, 70, 776, 54);
}
TEST(HomeViewport, InvalidGeometryCannotDivideOrEscape) {
  for (const auto value :
       {tile(grid(0, 6), 0, 0, 1, 1), tile(grid(2, 0), 0, 0, 1, 1), tile(grid(), 2, 0, 1, 1), tile(grid(), 0, 5, 2, 2),
        tile(grid(), 0, 0, 0, 1), tile(CompactGrid::forHomePanel(20, 20, 0, 0, 0, 0), 0, 0, 1, 1)}) {
    EXPECT_EQ(value.width, 0);
    EXPECT_EQ(value.height, 0);
  }
}
TEST(HomeViewport, EveryCustomGridPlacementRespectsBordersAndGutters) {
  for (uint8_t cols = 1; cols <= 12; ++cols)
    for (uint8_t rows = 1; rows <= 12; ++rows)
      for (uint8_t y = 0; y < rows; ++y)
        for (uint8_t x = 0; x < cols; ++x) {
          const auto value = grid(cols, rows);
          const auto r = tile(value, x, y, 1, 1);
          EXPECT_GE(r.x, 12);
          EXPECT_GE(r.y, 70);
          EXPECT_LE(r.x + r.width, 468);
          EXPECT_LE(r.y + r.height, 758);
          if (x + 1 < cols) {
            const auto next = tile(value, x + 1, y, 1, 1);
            EXPECT_EQ(next.x - r.x - r.width, 8);
          }
          if (y + 1 < rows) {
            const auto next = tile(value, x, y + 1, 1, 1);
            EXPECT_EQ(next.y - r.y - r.height, 8);
          }
        }
}
TEST(HomeViewport, ActualX4TopBezelKeepsApprovedCardsAndStatusInk) {
  expectBox(tile(CompactGrid::forHomePanel(480, 800, 9, 3, 3, 3), 0, 0, 1, 1), 12, 70, 224, 108);
  EXPECT_LE(CompactGrid::statusTextTop(48, 18, 9) + 18 + 6, 70);
}
