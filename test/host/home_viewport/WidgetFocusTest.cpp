#include <gtest/gtest.h>

#include "booksync/system/WidgetFocus.h"
TEST(WidgetFocus, EveryInteractiveClassicCardHasRoundedOuterFocus) {
  using namespace booksync;
  for (unsigned k = 0; k < unsigned(WidgetKind::Count); ++k) {
    const auto kind = static_cast<WidgetKind>(k);
    const auto f = widgetFocusStyle(kind, WidgetState::Known, {224, 108, 0, false, false}, true);
    EXPECT_EQ(f.cell.width != 0, !widgetReadOnly(kind)) << k;
    if (f.cell.width) {
      EXPECT_EQ(f.cell.x, -5);
      EXPECT_EQ(f.cell.width, 234);
      EXPECT_EQ(f.radius, 14);
      EXPECT_EQ(f.width, 2);
    }
    EXPECT_GT(widgetFocusStyle(kind, WidgetState::Oversize, {224, 108, 0, false, false}, true).cell.width, 0);
    EXPECT_EQ(widgetFocusStyle(kind, WidgetState::Known, {224, 108, 0, false, true}, true).cell.width, 0);
    EXPECT_EQ(widgetFocusStyle(kind, WidgetState::Known, {224, 108, 0, true, false}, true).cell.width, 0);
    EXPECT_EQ(widgetFocusStyle(kind, WidgetState::Known, {224, 108, 0, false, false}, false).cell.width, 0);
  }
}

TEST(WidgetFocus, ActionFocusRetainsControlCornerShape) {
  using namespace booksync;
  const WidgetCell c{10, 30, 50, 50};
  EXPECT_EQ(widgetActionFocus(c, 6).radius, 10);
  EXPECT_EQ(widgetActionFocus(c, 23).radius, 27);
  EXPECT_EQ(widgetActionFocus(c, 23).cell.width, 58);
}

TEST(WidgetFocus, ComposedDashboardFirstCardKeepsFocusEvenForReadOnlyStats) {
  using namespace booksync;
  EXPECT_GT(widgetFocusStyle(WidgetKind::Year, WidgetState::Known, {456, 108, 0, false, false}, true, true).cell.width,
            0);
}

TEST(WidgetFocus, ExpandedYearRetainsItsSpecimenContourOnlyWhenSelected) {
  using namespace booksync;
  const WidgetBox box{456, 224, 0, false, false};
  EXPECT_EQ(widgetFocusStyle(WidgetKind::Year, WidgetState::Known, box, true).cell.width, 466);
  EXPECT_EQ(widgetFocusStyle(WidgetKind::Year, WidgetState::Known, box, false).cell.width, 0);
}
