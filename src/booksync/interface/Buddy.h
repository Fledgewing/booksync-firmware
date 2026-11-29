// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/StatsWidgets.h"
namespace booksync {
struct BuddyWidget {
  int64_t sourceDay = 0;
  uint32_t seconds = 0, ageDays = 0;
  uint16_t bytes = sizeof(BuddyWidget);
  StatsCardState state = StatsCardState::NotSaved;
  bool timeKnown = false, stale = false, ageKnown = false;
  void clear() {
    sourceDay = seconds = ageDays = 0;
    bytes = sizeof(BuddyWidget);
    state = StatsCardState::NotSaved;
    timeKnown = stale = ageKnown = false;
  }
};
static_assert(sizeof(BuddyWidget) <= 32);
}  // namespace booksync
