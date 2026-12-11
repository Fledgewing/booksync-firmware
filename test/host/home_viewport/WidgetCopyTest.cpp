#include <gtest/gtest.h>

#include "booksync/system/WidgetCopy.h"
TEST(WidgetCopy, EveryWidgetUsesCompleteSharedOffAndUnsupportedReasons) {
  using namespace booksync;
  EXPECT_EQ(widgetStateCopy(WidgetState::Off), StrId::STR_HOME_SOURCE_OFF);
  EXPECT_EQ(widgetStateCopy(WidgetState::Unsupported), StrId::STR_HOME_SOURCE_UNSUPPORTED);
  EXPECT_NE(widgetStateCopy(WidgetState::NotSaved), widgetStateCopy(WidgetState::Empty));
  EXPECT_EQ(widgetStateCopy(WidgetState::Oversize), widgetStateCopy(WidgetState::Error));
}

TEST(WidgetCopy, HomeFooterCentresThePageLabelOnly) {
  const auto slot = booksync::homeFooterSlot(0, 480, 40);
  EXPECT_EQ(slot.x, 220);
  EXPECT_EQ(slot.width, 40);
  EXPECT_EQ(slot.x - 0, 480 - (slot.x + slot.width));
  // A label wider than the band is clamped to it, never off-centre.
  const auto wide = booksync::homeFooterSlot(10, 100, 300);
  EXPECT_EQ(wide.x, 10);
  EXPECT_EQ(wide.width, 100);
}

TEST(WidgetCopy, UnsetClockIsAShortPlaceholderNotAMessage) {
  EXPECT_EQ(booksync::homeClockUnknownCopy(), StrId::STR_HOME_CLOCK_UNKNOWN);
  EXPECT_NE(booksync::homeClockUnknownCopy(), StrId::STR_HOME_CLOCK_EMPTY);
}

TEST(WidgetCopy, LightHasItsApprovedLiteralUnsupportedReason) {
  EXPECT_EQ(booksync::lightUnsupportedCopy(), StrId::STR_HOME_LIGHT_UNSUPPORTED);
}
