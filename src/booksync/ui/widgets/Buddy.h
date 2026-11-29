// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Buddy.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct BuddyDrawing {
  WidgetCell title{}, owl{}, message{}, time{}, stale{}, retryTarget{};
};
struct Buddy {
  static StatsCardState buddyState(const BuddyWidget&);
  static auto buddyBoxFits(WidgetBox) -> bool;
  static WidgetCell buddyRetryCell(WidgetBox);
  static auto layoutBuddy(const BuddyWidget&, WidgetBox, BuddyDrawing&) -> bool;
};
}  // namespace booksync::widgets
