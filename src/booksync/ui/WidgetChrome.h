// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/ui/WidgetHost.h"
namespace booksync {
// Content never shares pixels with a card border or its external focus ring.
constexpr int WidgetInset = 8;
constexpr WidgetCell widgetRetryCell(WidgetBox box) { return {box.width - 70, box.height - WidgetInset - 40, 60, 40}; }
constexpr WidgetCell widgetAgeCell(WidgetBox box, int x = 10, int right = 10, int height = 12) {
  return {x, box.height - WidgetInset - height, box.width - x - right, height};
}
constexpr WidgetCell widgetMessageCell(WidgetBox box, bool withRetry) {
  return {10, 30, box.width - (withRetry ? 90 : 20), box.height - 30 - WidgetInset};
}
constexpr WidgetCell widgetRetryLabel(WidgetCell c) { return {c.x + 6, c.y + (c.height - 18) / 2, c.width - 12, 18}; }
}  // namespace booksync
