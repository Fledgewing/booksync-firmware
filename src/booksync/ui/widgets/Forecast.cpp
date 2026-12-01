// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Forecast.h"

namespace booksync::widgets {
ForecastAttribution Forecast::attributionCells(WidgetBox box, int y, int titleAdvance, int paceAdvance,
                                               int spaceAdvance) {
  const int paceWidth = paceAdvance + 2;  // Keep the final glyph's ink fringe.
  const int available = box.width - 20 - paceWidth - spaceAdvance;
  const int limit = available > 0 ? available : 0;
  const int titleCellWidth = titleAdvance < 0 ? 0 : (titleAdvance > limit ? limit : titleAdvance);
  return {{10, y, titleCellWidth, 18}, {10 + titleCellWidth + spaceAdvance, y, paceWidth, 18}};
}
bool Forecast::summaryPositions(const StatsCard& value, WidgetBox box, StatsSummary& out) {
  out = {};
  if (boundedStatsCard(value) != StatsCardState::Ready || box.textOnly || box.width < 120 || box.height < 80)
    return false;
  out = {box.height * 31 / 108, box.height * 70 / 108, box.height * 47 / 108, box.height * 85 / 108};
  return true;
}
}  // namespace booksync::widgets
