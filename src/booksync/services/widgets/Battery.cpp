// SPDX-License-Identifier: GPL-3.0-or-later
#include "Battery.h"

#include <cmath>
namespace booksync {
namespace {
constexpr uint64_t MaxEstimateSeconds = 365u * 86400u;
StatsMetric scaled(double value, double scale, uint64_t limit) {
  if (!std::isfinite(value) || value < 0 || value > static_cast<double>(limit) / scale) return {};
  return {static_cast<uint64_t>(std::llround(value * scale)), true};
}
}  // namespace
void projectBatteryWidget(const BatteryEvidence& source, BatteryProjection options, BatteryWidgetValue& out) {
  out.clear();
  out.state = options.enabled ? options.availability : StatsCardState::Off;
  if (out.state > StatsCardState::Oversize) out.state = StatsCardState::Unavailable;
  if (out.state != StatsCardState::Ready) return;
  if (!options.supported) {
    out.state = StatsCardState::Unsupported;
    return;
  }
  if (options.percentageKnown && options.percentage > 100) {
    out.state = StatsCardState::Unavailable;
    return;
  }
  if (!options.percentageKnown) {
    out.state = source.saved ? StatsCardState::Empty : StatsCardState::NotSaved;
    return;
  }
  out.percentage = options.percentage;
  out.percentageKnown = true;
  out.charging = options.charging;
  out.stale = options.stale;
  out.ageKnown = options.stale && options.ageKnown;
  out.ageDays = out.ageKnown ? options.ageDays : 0;
  if (!source.saved || !options.clockKnown || (source.measuredTimeKnown && source.measuredAt > options.now)) return;
  const auto& stats = source.measured;
  if (stats.reading && std::isfinite(stats.readingPctH) && stats.readingPctH > 0) {
    out.readingRate = scaled(stats.readingPctH, 100, 1000000);
    if (options.powerKnown && !options.charging)
      out.readingRemaining = scaled(double(options.percentage) / stats.readingPctH, 3600, MaxEstimateSeconds);
  }
  if (stats.standby && std::isfinite(stats.standbyPctH) && stats.standbyPctH > 0) {
    out.standbyRate = scaled(stats.standbyPctH, 100, 1000000);
    if (options.powerKnown && !options.charging)
      out.standbyRemaining = scaled(double(options.percentage) / stats.standbyPctH, 3600, MaxEstimateSeconds);
  }
  // Core's usual-use proof includes >=24 observed hours in the recent week and
  // a current non-gap sample. Rescale only a matching saved battery percentage.
  if (options.powerKnown && !options.charging && stats.timeLeft && stats.pctKnown && stats.pct == options.percentage &&
      (stats.timeLeftH > 0 || options.percentage == 0))
    out.usualSeconds = scaled(stats.timeLeftH, 3600, MaxEstimateSeconds);
  if (source.weekKnown && source.weekUsedHundredths <= 1000000) out.weekUsed = {source.weekUsedHundredths, true};
  if (source.lastChargeKnown && source.lastChargeUtc > 0 && options.now >= source.lastChargeUtc &&
      options.now - source.lastChargeUtc <= MaxEstimateSeconds)
    out.lastChargeAge = {options.now - source.lastChargeUtc, true};
  if (out.lastChargeAge.known && source.lastChargeLocalKnown && source.lastChargeLocal.weekday <= 6 &&
      source.lastChargeLocal.hour < 24 && source.lastChargeLocal.minute < 60) {
    out.lastChargeLocalKnown = true;
    out.lastChargeWeekday = source.lastChargeLocal.weekday;
    out.lastChargeHour = source.lastChargeLocal.hour;
    out.lastChargeMinute = source.lastChargeLocal.minute;
  }
}
}  // namespace booksync
