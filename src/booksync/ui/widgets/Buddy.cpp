#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Buddy.h"
namespace booksync::widgets {
StatsCardState Buddy::buddyState(const BuddyWidget& buddyValue) {
  if (buddyValue.bytes > sizeof(buddyValue)) return StatsCardState::Oversize;
  if (buddyValue.bytes != sizeof(buddyValue) || buddyValue.state > StatsCardState::Oversize)
    return StatsCardState::Unavailable;
  if (buddyValue.state == StatsCardState::Ready &&
      (!buddyValue.timeKnown || !buddyValue.seconds || buddyValue.seconds > 86400))
    return StatsCardState::Unavailable;
  return buddyValue.state;
}
bool Buddy::buddyBoxFits(WidgetBox box) { return !box.textOnly && box.width >= 212 && box.height >= 104; }
WidgetCell Buddy::buddyRetryCell(WidgetBox box) {
  return buddyBoxFits(box) ? widgetRetryCell(box) : WidgetCell{};
}
bool Buddy::layoutBuddy(const BuddyWidget& buddyValue, WidgetBox box, BuddyDrawing& out) {
  out = {};
  if (!buddyBoxFits(box)) return false;
  out.title = {10, 6, box.width - 42, 18};
  const auto state = buddyValue.bytes ? buddyState(buddyValue) : StatsCardState::Unavailable;
  if (state == StatsCardState::Ready) {
    out.owl = {10, 40, 46, 46};
    out.message = {66, 46, box.width - 76, 18};
    out.time = {66, 69, box.width - 76, 20};
    if (buddyValue.stale) out.stale = widgetAgeCell(box);
  } else {
    out.message = widgetMessageCell(box, false);
    if (state == StatsCardState::Unavailable || state == StatsCardState::Oversize) {
      out.retryTarget = buddyRetryCell(box);
      out.message = widgetMessageCell(box, true);
    }
  }
  return true;
}
}  // namespace booksync::widgets
