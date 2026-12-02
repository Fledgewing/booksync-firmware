#include <gtest/gtest.h>

#include "booksync/ui/WidgetChrome.h"
TEST(WidgetChrome, RetryAndAgeKeepEightPixelClearanceAtEverySpan) {
  using namespace booksync;
  for (int w : {224, 456})
    for (int h : {108, 224}) {
      WidgetBox box{w, h};
      auto retry = widgetRetryCell(box), label = widgetRetryLabel(retry), age = widgetAgeCell(box),
           msg = widgetMessageCell(box, true);
      EXPECT_LE(retry.y + retry.height, h - 8);
      EXPECT_LE(age.y + age.height, h - 8);
      EXPECT_GE(label.y, retry.y + 6);
      EXPECT_LE(label.y + label.height, retry.y + retry.height - 6);
      EXPECT_EQ(msg.width, w - 20);
      EXPECT_LE(msg.y + msg.height + WidgetInset, retry.y);
      EXPECT_LE(msg.y + msg.height, h - 8);
    }
}
