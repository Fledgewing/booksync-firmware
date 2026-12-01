#include <gtest/gtest.h>
#include "booksync/ui/WidgetFocus.h"
TEST(WidgetFocus, EveryInteractiveClassicCardHasRoundedOuterFocus) {
  using namespace booksync;
  for (unsigned k = 0; k < unsigned(WidgetKind::Count); ++k) {
    const auto kind = static_cast<WidgetKind>(k);
    const auto f = widgetFocusStyle(kind, WidgetState::Known, {224,108,0,false,false}, true);
    EXPECT_EQ(f.cell.width != 0, !widgetReadOnly(kind)) << k;
    if (f.cell.width) { EXPECT_EQ(f.cell.x, -5); EXPECT_EQ(f.cell.width, 234); EXPECT_GT(f.radius, 0); }
    EXPECT_GT(widgetFocusStyle(kind,WidgetState::Oversize,{224,108,0,false,false},true).cell.width,0);
    EXPECT_EQ(widgetFocusStyle(kind,WidgetState::Known,{224,108,0,false,true},true).cell.width,0);
    EXPECT_EQ(widgetFocusStyle(kind,WidgetState::Known,{224,108,0,true,false},true).cell.width,0);
    EXPECT_EQ(widgetFocusStyle(kind,WidgetState::Known,{224,108,0,false,false},false).cell.width,0);
  }
}
