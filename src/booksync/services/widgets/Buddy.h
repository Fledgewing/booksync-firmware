// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Buddy.h"
#include "booksync/services/ReadingStats.h"
namespace booksync {
struct BuddyProjection {
  int64_t localDay = 0;
  StatsCardState availability = StatsCardState::Ready;
  bool dateKnown = false, enabled = true, stale = false;
};
void projectBuddyWidget(const StatsSnapshot&, BuddyProjection, BuddyWidget&);
}  // namespace booksync
