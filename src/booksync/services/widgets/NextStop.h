// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/NextStop.h"
#include "booksync/reader/ChapterCapture.h"
namespace booksync {
struct RouteProjection {
  RouteCardState availability = RouteCardState::Ready;
  uint32_t ageDays = 0;
  bool enabled = true, stale = false, ageKnown = false;
};
void projectNextStopWidget(const reader::ChapterValue&, RouteProjection, NextStopWidget&);
}  // namespace booksync
