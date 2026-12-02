// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/ui/widgets/StatsSummary.h"
namespace booksync::widgets {
struct ForecastAttribution {
  WidgetCell title{}, pace{};
};
class Forecast {
 public:
  static ForecastAttribution attributionCells(WidgetBox, int y, int titleAdvance, int paceAdvance, int spaceAdvance);
  static auto summaryPositions(const StatsCard&, WidgetBox, StatsSummary&) -> bool;
};
}  // namespace booksync::widgets
