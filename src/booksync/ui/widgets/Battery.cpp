#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Battery.h"
namespace booksync::widgets {
StatsCardState Battery::batteryCardState(const BatteryWidgetValue& batteryValue) {
  if (batteryValue.bytes > sizeof(batteryValue)) return StatsCardState::Oversize;
  if (batteryValue.bytes != sizeof(batteryValue) || batteryValue.state > StatsCardState::Oversize)
    return StatsCardState::Unavailable;
  if (batteryValue.state == StatsCardState::Ready && (!batteryValue.percentageKnown || batteryValue.percentage > 100))
    return StatsCardState::Unavailable;
  if (batteryValue.state == StatsCardState::Ready) {
    if (!batteryValue.percentage && ((batteryValue.usualSeconds.known && batteryValue.usualSeconds.value) ||
                                     (batteryValue.readingRemaining.known && batteryValue.readingRemaining.value) ||
                                     (batteryValue.standbyRemaining.known && batteryValue.standbyRemaining.value)))
      return StatsCardState::Unavailable;
    if (batteryValue.lastChargeLocalKnown &&
        (batteryValue.lastChargeWeekday > 6 || batteryValue.lastChargeHour > 23 || batteryValue.lastChargeMinute > 59))
      return StatsCardState::Unavailable;
    constexpr uint64_t MaxSeconds = 31536000;
    if ((batteryValue.usualSeconds.known && batteryValue.usualSeconds.value > MaxSeconds) ||
        (batteryValue.readingRemaining.known && batteryValue.readingRemaining.value > MaxSeconds) ||
        (batteryValue.standbyRemaining.known && batteryValue.standbyRemaining.value > MaxSeconds) ||
        (batteryValue.lastChargeAge.known && batteryValue.lastChargeAge.value > MaxSeconds) ||
        (batteryValue.readingRate.known && batteryValue.readingRate.value > 1000000) ||
        (batteryValue.standbyRate.known && batteryValue.standbyRate.value > 1000000) ||
        (batteryValue.weekUsed.known && batteryValue.weekUsed.value > 1000000))
      return StatsCardState::Unavailable;
  }
  return batteryValue.state;
}
bool Battery::batteryBoxFits(WidgetBox box) {
  if (box.textOnly) return false;
  if (box.spanW || box.spanH) {
    if (box.spanW == 2 && box.spanH == 2) return box.width >= 440 && box.height >= 216;
    if (box.spanW != 1 || box.spanH != 1) return false;
  }
  return box.width >= 212 && box.height >= 104;
}
WidgetCell Battery::batteryRetryCell(WidgetBox box) {
  return batteryBoxFits(box) ? widgetRetryCell(box) : WidgetCell{};
}
bool Battery::layoutBattery(const BatteryWidgetValue& batteryValue, WidgetBox box, BatteryDrawing& out) {
  out = {};
  if (!batteryBoxFits(box)) return false;
  out.title = {10, 6, box.width - 42, 18};
  out.expanded = box.spanW ? box.spanW == 2 && box.spanH == 2 : box.width >= 440 && box.height >= 216;
  const auto state = batteryValue.bytes ? batteryCardState(batteryValue) : StatsCardState::Unavailable;
  if (state == StatsCardState::Ready) {
    out.gauge = {10, 40, 42, 17};
    out.percentageCell = {58, 29, box.width - 68, 35};
    out.estimate = {10, 69, box.width - 20, 14};
    out.source = {10, 86, box.width - 20, 12};
    if (out.expanded) {
      out.gauge = {10, 48, 42, 17};
      out.percentageCell = {58, 37, 120, 35};
      out.estimate = {10, 86, 180, 36};
      out.source = {10, 125, 180, 12};
      out.details = {210, 34, box.width - 220, 140};
      out.lastCharge = {10, batteryValue.stale ? 184 : 190, box.width - 20, 14};
    }
    if (batteryValue.stale) {
      out.saved = widgetAgeCell(box);
      if (!out.expanded) {
        out.estimate = {10, 61, box.width - 20, 12};
        out.source = {10, 75, box.width - 20, 11};
      }
    }
  } else {
    out.message = widgetMessageCell(box, false);
    if (state == StatsCardState::Unavailable || state == StatsCardState::Oversize) {
      out.message = widgetMessageCell(box, true);
      out.retryTarget = batteryRetryCell(box);
    }
  }
  return true;
}
}  // namespace booksync::widgets
