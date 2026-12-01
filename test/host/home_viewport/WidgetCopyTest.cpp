#include <gtest/gtest.h>

#include "booksync/system/WidgetCopy.h"
TEST(WidgetCopy, EveryWidgetUsesCompleteSharedOffAndUnsupportedReasons) {
  using namespace booksync;
  EXPECT_EQ(widgetStateCopy(WidgetState::Off), StrId::STR_HOME_SOURCE_OFF);
  EXPECT_EQ(widgetStateCopy(WidgetState::Unsupported), StrId::STR_HOME_SOURCE_UNSUPPORTED);
  EXPECT_NE(widgetStateCopy(WidgetState::NotSaved), widgetStateCopy(WidgetState::Empty));
  EXPECT_EQ(widgetStateCopy(WidgetState::Oversize), widgetStateCopy(WidgetState::Error));
}

TEST(WidgetCopy, ButtonOnlyHomeNeverOffersTouchInstructions) {
  EXPECT_EQ(booksync::homeFooterHint(false), StrId::STR_HOME_BUTTON_CARD_HINT);
  EXPECT_EQ(booksync::homeFooterHint(true), StrId::STR_HOME_TAP_CARD_COVER);
}

TEST(WidgetCopy, LightHasItsApprovedLiteralUnsupportedReason) {
  EXPECT_EQ(booksync::lightUnsupportedCopy(), StrId::STR_HOME_LIGHT_UNSUPPORTED);
}
