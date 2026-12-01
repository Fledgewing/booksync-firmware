// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <gtest/gtest.h>

#include "booksync/system/WidgetFocus.h"
#include "booksync/ui/WidgetChrome.h"

namespace booksync::test {
// Pinned F40w compact error specimens require complete copy and Retry, not a
// 50px target. The audited widget chrome uses a 60x40 paint/hit cell BELOW the
// explanation. Keep explicit specimen dimensions and independent safety checks.
inline void expectRetryBelowMessage(WidgetBox box, WidgetCell message, WidgetCell retry) {
  EXPECT_EQ(retry.width, 60);
  EXPECT_EQ(retry.height, 40);
  EXPECT_EQ(retry.x, box.width - 70);
  EXPECT_EQ(retry.y, box.height - 48);
  EXPECT_GE(retry.x, 8);
  EXPECT_GE(retry.y, 8);
  EXPECT_LE(retry.x + retry.width, box.width - 8);
  EXPECT_LE(retry.y + retry.height, box.height - 8);
  EXPECT_EQ(message.x, 10);
  EXPECT_EQ(message.y, 30);
  EXPECT_EQ(message.width, box.width - 20);
  EXPECT_GE(message.height, 14);  // Complete single-line 12px state copy.
  EXPECT_LE(message.y + message.height + 8, retry.y);

  const auto label = widgetRetryLabel(retry);
  EXPECT_GE(label.x, retry.x + 6);
  EXPECT_GE(label.y, retry.y + 6);
  EXPECT_LE(label.x + label.width, retry.x + retry.width - 6);
  EXPECT_LE(label.y + label.height, retry.y + retry.height - 6);

  // The external Classic contour belongs to the reserved chrome slot, not the
  // paint/hit rectangle. It must remain inside that slot AND the card, with a
  // clear gap to the explanation even at the smallest admitted card height.
  const auto focus = widgetActionFocus(retry, 6).cell;
  EXPECT_GE(focus.x, retry.x - 8);
  EXPECT_GE(focus.y, retry.y - 8);
  EXPECT_LE(focus.x + focus.width, retry.x + retry.width + 8);
  EXPECT_LE(focus.y + focus.height, retry.y + retry.height + 8);
  EXPECT_GE(focus.x, 0);
  EXPECT_GE(focus.y, message.y + message.height + 4);
  EXPECT_LE(focus.x + focus.width, box.width);
  EXPECT_LE(focus.y + focus.height, box.height);
}
}  // namespace booksync::test
