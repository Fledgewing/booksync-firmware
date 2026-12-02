#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Achievements.h"
namespace booksync::widgets {
TimeCardState Achievements::awardState(const AchievementWidget& value) {
  if (value.status.bytes > sizeof(value)) return TimeCardState::Oversize;
  if (value.status.bytes != sizeof(value) || value.status.state > TimeCardState::Oversize)
    return TimeCardState::Unavailable;
  if (value.status.state != TimeCardState::Ready) return value.status.state;
  if (!value.account.owner || !value.account.epoch || value.earned > value.total || value.latest.back() ||
      value.next.back() || value.unit > AchievementUnit::Books ||
      (value.progressKnown &&
       (!(value.threshold > 0 && value.threshold <= 1e12 && value.progress >= 0 && value.progress <= value.threshold))))
    return TimeCardState::Unavailable;
  auto awardDigits = [](uint64_t n) {
    unsigned digitCount = 1;
    while (n >= 10) {
      n /= 10;
      ++digitCount;
    }
    return digitCount;
  };
  if (awardDigits(value.earned) * 17 + awardDigits(value.total) * 9 + 12 > 75 || value.total > 99999999 ||
      (value.progressKnown && value.threshold > 99999999))
    return TimeCardState::Oversize;
  return TimeCardState::Ready;
}
bool Achievements::layoutAwards(const AchievementWidget& value, WidgetBox box, AchievementDrawing& out) {
  out = {};
  if (box.textOnly || box.width < 350 || box.height < 104) return false;
  if (awardState(value) == TimeCardState::Ready) {
    const int width = (box.width - 20 - 75 - 32) * 10 / 22;
    const int right = 101 + width + 16;
    out.earnedCell = {10, 34, 75, 40};
    out.latestCell = {101, 33, width, 55};
    out.nextCell = {right, 33, box.width - right - 10, 40};
    out.sourceCell = {10, 78, 75, 14};
    out.trackCell = {right, 80, box.width - right - 10, 5};
    if (value.progressKnown) out.fillPercent = uint8_t(value.progress / value.threshold * 100 + 0.5);
    if (value.status.stale) out.savedCell = widgetAgeCell(box);
  } else {
    out.message = widgetMessageCell(box, false);
    const auto state = awardState(value);
    if (state == TimeCardState::Unavailable || state == TimeCardState::Oversize) {
      out.message = widgetMessageCell(box, true);
      out.retryTarget = widgetRetryCell(box);
    }
  }
  return true;
}
}  // namespace booksync::widgets
