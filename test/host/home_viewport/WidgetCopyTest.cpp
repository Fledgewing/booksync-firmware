#include <gtest/gtest.h>

#include "booksync/ui/WidgetCopy.h"
TEST(WidgetCopy, EveryWidgetUsesCompleteSharedOffAndUnsupportedReasons) {
  using namespace booksync;
  EXPECT_EQ(widgetStateCopy(WidgetState::Off), StrId::STR_HOME_SOURCE_OFF);
  EXPECT_EQ(widgetStateCopy(WidgetState::Unsupported), StrId::STR_HOME_SOURCE_UNSUPPORTED);
  EXPECT_NE(widgetStateCopy(WidgetState::NotSaved), widgetStateCopy(WidgetState::Empty));
  EXPECT_EQ(widgetStateCopy(WidgetState::Oversize), widgetStateCopy(WidgetState::Error));
}
