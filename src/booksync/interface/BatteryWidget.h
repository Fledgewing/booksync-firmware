// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/StatsWidgets.h"
namespace booksync {
struct BatteryWidgetValue {
  StatsMetric usualSeconds{}, readingRemaining{}, standbyRemaining{}, readingRate{}, standbyRate{}, weekUsed{},
      lastChargeAge{};
  uint32_t ageDays = 0;
  uint16_t bytes = sizeof(BatteryWidgetValue);
  StatsCardState state = StatsCardState::NotSaved;
  uint8_t percentage = 0, lastChargeWeekday = 0, lastChargeHour = 0, lastChargeMinute = 0;
  bool lastChargeLocalKnown = false;
  bool percentageKnown = false, charging = false, stale = false, ageKnown = false;
  void clear() {
    usualSeconds = readingRemaining = standbyRemaining = readingRate = standbyRate = weekUsed = lastChargeAge = {};
    ageDays = percentage = lastChargeWeekday = lastChargeHour = lastChargeMinute = 0;
    lastChargeLocalKnown = false;
    bytes = sizeof(BatteryWidgetValue);
    state = StatsCardState::NotSaved;
    percentageKnown = charging = stale = ageKnown = false;
  }
};
static_assert(sizeof(BatteryWidgetValue) <= 160);
}  // namespace booksync
