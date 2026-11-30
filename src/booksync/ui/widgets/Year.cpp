// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Year.h"

namespace booksync::widgets {
bool Year::heatCell(const StatsCard& statsValue, const StatsYear& heat, WidgetBox box, unsigned index, StatsMark& out) {
  out = {};
  if (boundedStatsCard(statsValue) != StatsCardState::Ready || box.textOnly || box.width < 240 || box.height < 80 ||
      heat.count > 366 || index >= heat.count || heat.firstWeekday > 6 || heat.marks[index] > 6)
    return false;
  // The approved compact strip packs seven days per column starting at Jan 1;
  // no weekday labels are shown. Keep every source day's known/future state.
  const unsigned offset = index;
  const bool expanded = box.height >= 180;
  const int left = expanded ? 12 : box.width * 94 / 456;
  const int top = expanded ? box.height * 112 / 224 : box.height * 45 / 108;
  const int pitchX = (box.width - left - 12) / 54;
  const int verticalSpan = expanded ? box.height * 48 / 224 : box.height * 39 / 108;
  if (pitchX < 2 || verticalSpan < 12) return false;
  const int size = pitchX >= 5 ? 4 : pitchX - 1;
  const auto level = heat.marks[index];
  out = {left + int(offset / 7) * (box.width - left - 12) / 54,
         top + int(offset % 7) * verticalSpan / 6,
         size,
         size,
         level != 0,
         level >= 2 && level <= 5,
         false,
         level == 6};
  return true;
}
}  // namespace booksync::widgets
