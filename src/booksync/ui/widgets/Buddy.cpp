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
  return buddyBoxFits(box) ? WidgetCell{box.width - 70, box.height - 50, 60, 50} : WidgetCell{};
}
bool Buddy::layoutBuddy(const BuddyWidget& buddyValue, WidgetBox box, BuddyDrawing& out) {
  out = {};
  if (!buddyBoxFits(box)) return false;
  out.title = {10, 6, box.width - 42, 18};
  const auto state = buddyValue.bytes ? buddyState(buddyValue) : StatsCardState::Unavailable;
  if (state == StatsCardState::Ready) {
    out.owl = {10, 34, 46, 46};
    out.message = {66, 30, box.width - 76, 34};
    out.time = {66, 65, box.width - 76, 24};
    if (buddyValue.stale) out.stale = {10, box.height - 14, box.width - 20, 12};
  } else {
    out.message = {10, 31, box.width - 20, 42};
    if (state == StatsCardState::Unavailable || state == StatsCardState::Oversize) {
      out.retryTarget = buddyRetryCell(box);
      out.message.width = box.width - 90;
    }
  }
  return true;
}
}  // namespace booksync::widgets
