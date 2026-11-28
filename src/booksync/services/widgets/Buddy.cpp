// SPDX-License-Identifier: GPL-3.0-or-later
#include "Buddy.h"
namespace booksync {
void projectBuddyWidget(const StatsSnapshot& source, BuddyProjection options, BuddyWidget& out) {
  out.clear();
  out.state = options.enabled ? options.availability : StatsCardState::Off;
  if (out.state > StatsCardState::Oversize) out.state = StatsCardState::Unavailable;
  if (out.state != StatsCardState::Ready) return;
  const auto& coverage = source.nativeTodayCoverage;
  if (!options.dateKnown || !coverage.saved || !source.nativeToday.known) {
    out.state = StatsCardState::NotSaved;
    return;
  }
  if (coverage.origin != ReadingOrigin::ThisReader) {
    out.state = StatsCardState::Unsupported;
    return;
  }
  if (source.firstDay > INT64_MAX - ReadingStats::Days + 1) {
    out.state = StatsCardState::Unavailable;
    return;
  }
  const auto day = source.firstDay + ReadingStats::Days - 1;
  if (day < 0 || options.localDay < 0) {
    out.state = StatsCardState::Unavailable;
    return;
  }
  if (day > options.localDay || (day != options.localDay && !options.stale)) {
    out.state = StatsCardState::NotSaved;
    return;
  }
  const uint64_t age = static_cast<uint64_t>(options.localDay) - static_cast<uint64_t>(day);
  if (source.nativeToday.value > 86400 || age > UINT32_MAX) {
    out.state = StatsCardState::Unavailable;
    return;
  }
  out.sourceDay = day;
  out.seconds = static_cast<uint32_t>(source.nativeToday.value);
  out.timeKnown = true;
  out.stale = options.stale;
  out.ageKnown = options.stale;
  out.ageDays = options.stale ? static_cast<uint32_t>(age) : 0;
  out.state = out.seconds ? StatsCardState::Ready : StatsCardState::Empty;
}
}  // namespace booksync
