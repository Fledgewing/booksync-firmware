// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/BatteryWidget.h"
#include "booksync/interface/Clock.h"
#include "booksync/services/Battery.h"
namespace booksync {
struct BatteryEvidence {
  battery::Summary measured{};
  ClockDateTime lastChargeLocal{};
  uint64_t weekUsedHundredths = 0, lastChargeUtc = 0;
  uint32_t measuredAt = 0;
  bool measuredTimeKnown = false;
  bool saved = false, weekKnown = false, lastChargeKnown = false, lastChargeLocalKnown = false;
};
struct BatteryProjection {
  StatsCardState availability = StatsCardState::Ready;
  uint64_t now = 0;
  uint32_t ageDays = 0;
  uint8_t percentage = 0;
  bool supported = true, percentageKnown = false, charging = false, powerKnown = true, clockKnown = false,
       enabled = true, stale = false, ageKnown = false;
};
void projectBatteryWidget(const BatteryEvidence&, BatteryProjection, BatteryWidgetValue&);
}  // namespace booksync
