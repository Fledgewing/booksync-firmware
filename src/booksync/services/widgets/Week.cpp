// SPDX-License-Identifier: GPL-3.0-or-later
#include "Week.h"
namespace booksync {
void projectWeek(const StatsSnapshot& stats, const StatsProjection& options, StatsCard& out) {
  if (!startStatsCard(options, stats.daysCoverage, out)) return;
  const auto weekday = (stats.firstDay + ReadingStats::Days - 1 + 3) % 7;
  // Seven civil days ending today, oldest first. weekday is Monday=0;
  // firstWeekday is Sunday=0 for the UI labels. Six days back is +1 mod 7.
  out.currentDay = 6;
  out.firstWeekday = uint8_t(((weekday < 0 ? weekday + 7 : weekday) + 2) % 7);
  bool any = false, all = true;
  for (unsigned i = 0; i < 7; ++i) {
    const auto day = stats.days[ReadingStats::Days - 7 + i];
    out.days[i] = statsMetric(day);
    all &= day.known;
    if (!day.known) continue;
    any = true;
    if (day.value > UINT64_MAX - out.value.value) {
      out.state = StatsCardState::Oversize;
      return;
    }
    out.value.value += day.value;
  }
  out.hours = out.value.value / 3600;
  out.minutes = uint8_t(out.value.value / 60 % 60);
  out.value.known = any;
  out.complete &= all;
  out.state = !any ? StatsCardState::NotSaved : all && !out.value.value ? StatsCardState::Empty : StatsCardState::Ready;
}
}  // namespace booksync
