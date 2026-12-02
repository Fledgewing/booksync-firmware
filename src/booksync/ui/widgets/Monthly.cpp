// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Monthly.h"
namespace booksync::widgets {
WidgetCell Monthly::baseline(WidgetBox box, bool stale) {
  (void)stale;
  const int left = box.width * 114 / 456;
  return {left, box.height * 85 / 108 - 1, box.width - left - 12, 1};
}
bool Monthly::monthColumn(const StatsCard& statsValue, const StatsMonths& months, WidgetBox box, unsigned index,
                          StatsMark& out) {
  out = {};
  if (boundedStatsCard(statsValue) != StatsCardState::Ready || box.textOnly || box.width < 240 || box.height < 80 ||
      months.currentMonth > 11 || index >= 12)
    return false;
  uint64_t peak = 1;
  for (const auto& month : months.totals)
    if (month.known && month.value > peak) peak = month.value;
  const int left = box.width * 114 / 456, pitch = (box.width - left - 12) / 12;
  const int barHeight = box.height * 46 / 108, chartBottom = box.height * 85 / 108;
  const auto value = months.totals[index];
  const int height = value.known && value.value == peak ? barHeight
                     : !value.known                     ? barHeight
                     : peak <= UINT64_MAX / barHeight   ? int(value.value * barHeight / peak)
                                                        : int(value.value / (peak / barHeight + 1));
  out = {left + int(index) * (box.width - left - 12) / 12,
         chartBottom - (height ? height : 1),
         pitch - 4,
         height ? height : 1,
         value.known,
         value.value != 0,
         index == months.currentMonth,
         false};
  return true;
}
}  // namespace booksync::widgets
