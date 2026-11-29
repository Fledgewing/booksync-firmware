// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Word.h"
#include "booksync/services/LookupPool.h"
namespace booksync {
struct WordProjection {
  StatsCardState availability = StatsCardState::Ready;
  uint32_t ageDays = 0;
  bool enabled = true, dateKnown = true, stale = false, ageKnown = false, lookupAvailable = false;
};
void projectWordWidget(const LookupPoolValue&, WordProjection, WordWidget&);
}  // namespace booksync
