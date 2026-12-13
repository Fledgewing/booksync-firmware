#include <gtest/gtest.h>

#include "booksync/ui/HomeCards.h"
using namespace booksync;
using namespace booksync::homecards;
namespace {
// Portrait panels minus the default viewable insets (ScreenInsets: 9 top, 3
// on the other edges), which UITheme::getScreenSafeArea removes on device.
constexpr Box x4Area = cardsArea(3, 9, 474, 800 - 3);
constexpr Box x3Area = cardsArea(3, 9, 522, 792 - 3);
}  // namespace

TEST(HomeCards, ChromeIsLargeEnoughToReadAndTouch) {
  // The status bar holds 25 px bold text; tabs and rows exceed the 44 px target.
  EXPECT_GE(StatusPixels, 44);
  EXPECT_GE(TabPixels, 56);
  EXPECT_GE(RowPixels, 52);
  EXPECT_EQ(x4Area.y, 9 + StatusPixels + Margin);
  EXPECT_EQ(x4Area.y + x4Area.height, 800 - 3 - TabPixels - Margin);
}

TEST(HomeCards, DefaultHomeFitsOneScreenOnBothDevices) {
  // Continue, Streak + Week paired, Sync: the reading essentials on one screen.
  const WidgetKind kinds[] = {WidgetKind::Continue, WidgetKind::Streak, WidgetKind::Week, WidgetKind::Sync,
                              WidgetKind::Shelf};
  for (auto area : {x4Area, x3Area}) {
    const auto p = plan(kinds, 5, 0, area);
    ASSERT_EQ(p.next, 5);                           // the also-reading list fits too
    EXPECT_EQ(p.slots[1].box.y, p.slots[2].box.y);  // stats share a row
    EXPECT_EQ(p.slots[1].box.width, p.slots[2].box.width);
    EXPECT_EQ(p.slots[2].box.x + p.slots[2].box.width, area.x + area.width);
    for (uint8_t i = 0; i < p.count; ++i) {
      EXPECT_LE(p.slots[i].box.y + p.slots[i].box.height, area.y + area.height);
      EXPECT_GE(p.slots[i].box.width, 200);  // never a cramped third-width tile
    }
  }
}

TEST(HomeCards, OverflowStartsTheNextScreenAndPagesBack) {
  const WidgetKind kinds[] = {WidgetKind::Continue, WidgetKind::Shelf, WidgetKind::Discover, WidgetKind::Lists};
  const auto first = plan(kinds, 4, 0, x4Area);
  ASSERT_LT(first.next, 4);
  const auto second = plan(kinds, 4, first.next, x4Area);
  EXPECT_EQ(second.slots[0].box.y, x4Area.y);
  EXPECT_EQ(previousFirst(kinds, 4, first.next, x4Area), 0);
}

TEST(HomeCards, AnOversizedFirstCardIsClippedNotSkipped) {
  const WidgetKind kinds[] = {WidgetKind::Shelf};
  const Box tiny{0, 0, 300, 100};
  const auto p = plan(kinds, 1, 0, tiny);
  ASSERT_EQ(p.count, 1);
  EXPECT_EQ(p.slots[0].box.height, 100);
  EXPECT_EQ(p.next, 1);
}

TEST(HomeCards, CardHeightNeverDependsOnLoadState) {
  // Heights come from the kind only: a list reserves all its rows while loading.
  EXPECT_EQ(height(WidgetKind::Shelf), CardTitle + MaxRows * RowPixels + 8);
  EXPECT_EQ(height(WidgetKind::Shelf), height(WidgetKind::Discover));
}

TEST(HomeCards, TouchHitsMatchPaintedRowsAndTiles) {
  const Box card{12, 100, 456, height(WidgetKind::Shelf)};
  EXPECT_EQ(cardHit(WidgetKind::Shelf, card, 40, 110), -1);
  const auto row1 = listRow(card, 1);
  EXPECT_EQ(cardHit(WidgetKind::Shelf, card, row1.x + 5, row1.y + 5), 1);
  EXPECT_EQ(cardHit(WidgetKind::Shelf, card, 40, 99), -2);
  const Box menu{12, 100, 456, height(WidgetKind::Library)};
  for (int item = 0; item < 4; ++item) {
    const auto tile = menuTile(menu, item);
    EXPECT_GE(tile.height, 56);
    EXPECT_EQ(cardHit(WidgetKind::Library, menu, tile.x + tile.width / 2, tile.y + tile.height / 2), item);
  }
}

TEST(HomeCards, ThreeTabsReachEveryAreaInOneTap) {
  ASSERT_EQ(TabCount, 3);
  EXPECT_EQ(TabOrder[0], Tab::Home);
  EXPECT_EQ(TabOrder[1], Tab::Library);
  EXPECT_EQ(TabOrder[2], Tab::Settings);
  for (const int width : {480, 528}) {
    int covered = 0;
    for (uint8_t t = 0; t < TabCount; ++t) {
      const auto box = tabBox(0, width, 792, t, TabCount);
      EXPECT_EQ(box.x, covered);
      EXPECT_GE(box.width, 150);  // "Settings" in bold 25 px fits with margin
      EXPECT_EQ(box.y, 792 - TabPixels);
      covered += box.width;
    }
    EXPECT_EQ(covered, width);
  }
}
