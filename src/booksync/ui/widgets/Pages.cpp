// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Pages.h"
namespace booksync::widgets {
WidgetCell Pages::divider(WidgetBox box) {
  // The shared two-column card uses a 10px grid gap and a border on the
  // second column, extending through both the value and caption lines.
  const int unit = box.height < 108 ? box.height : 108;
  return {box.width / 2 + 5, unit * 32 / 108, 1, unit * 46 / 108};
}
bool Pages::summaryPositions(const StatsCard& statsValue, WidgetBox box, StatsSummary& out) {
  out = {};
  if (boundedStatsCard(statsValue) != StatsCardState::Ready || box.textOnly || box.width < 120 || box.height < 80)
    return false;
  out = {box.height * 20 / 108, box.height * 52 / 108, box.height * 85 / 108,
         box.height * (statsValue.stale ? 66 : 85) / 108};
  return true;
}
}  // namespace booksync::widgets
