// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Forecast.h"

#include <algorithm>
namespace booksync::widgets {
ForecastAttribution Forecast::attributionCells(WidgetBox box, int y, int titleAdvance, int paceAdvance,
                                               int spaceAdvance) {
  const int paceWidth = paceAdvance + 2;  // Keep the final glyph's ink fringe.
  const int titleWidth = std::clamp(titleAdvance, 0, std::max(0, box.width - 20 - paceWidth - spaceAdvance));
  return {{10, y, titleWidth, 18}, {10 + titleWidth + spaceAdvance, y, paceWidth, 18}};
}
bool Forecast::summaryPositions(const StatsCard& value, WidgetBox box, StatsSummary& out) {
  out = {};
  if (boundedStatsCard(value) != StatsCardState::Ready || box.textOnly || box.width < 120 || box.height < 80)
    return false;
  out = {box.height * 23 / 108, box.height * 57 / 108, box.height * 90 / 108,
         box.height * (value.stale ? 73 : 85) / 108};
  return true;
}
}  // namespace booksync::widgets
