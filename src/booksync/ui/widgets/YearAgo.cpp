#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/YearAgo.h"
namespace booksync::widgets {
PersonalCardState YearAgo::datedState(const YearAgoWidget& value) {
  if (value.status.bytes > sizeof(value)) return PersonalCardState::Oversize;
  if (value.status.bytes != sizeof(value) || value.status.state > PersonalCardState::Oversize)
    return PersonalCardState::Unavailable;
  if (value.status.state != PersonalCardState::Ready) return value.status.state;
  if (value.status.origin == PersonalOrigin::Unknown || value.status.origin > PersonalOrigin::Account ||
      !value.book.title[0] || value.book.title.back() || !value.status.total || value.year < 1970 ||
      value.year > 9998 || !value.month || value.month > 12 || !value.day)
    return PersonalCardState::Unavailable;
  static constexpr uint8_t lengths[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const bool datedLeapYear = value.year % 4 == 0 && (value.year % 100 != 0 || value.year % 400 == 0);
  if (value.day > lengths[value.month - 1] + (value.month == 2 && datedLeapYear)) return PersonalCardState::Unavailable;
  if (value.status.origin == PersonalOrigin::Account && (!value.status.owner || !value.status.accountEpoch))
    return PersonalCardState::Unavailable;
  if ((value.secondsKnown && value.seconds / 60 > 9999) || (value.daysKnown && value.days > 9999))
    return PersonalCardState::Oversize;
  if (value.percentKnown && value.percent > 100) return PersonalCardState::Unavailable;
  if (value.stopKnown && !value.stopIsChapter && value.pages && value.stop > value.pages) return PersonalCardState::Unavailable;
  return PersonalCardState::Ready;
}
uint8_t YearAgo::historicalPercent(const YearAgoWidget& value) {
  if (value.percentKnown) return value.percent <= 100 ? value.percent : 255;
  return value.stopKnown && !value.stopIsChapter && value.pages && value.stop <= value.pages ? uint8_t(uint64_t(value.stop) * 100 / value.pages)
                                                                     : 255;
}
bool YearAgo::layoutDated(const YearAgoWidget& value, WidgetBox box, YearAgoDrawing& out) {
  out = {};
  if (box.textOnly || box.width < 180 || box.height < 104) return false;
  out.title = {10, 6, box.width - 42, 18};
  if (datedState(value) == PersonalCardState::Ready) {
    out.book = {10, 29, box.width - 20, 17};
    const int width = (box.width - 30) / 3;
    out.minutes = {10, 49, width, 23};
    out.days = {15 + width, 49, width, 23};
    out.percent = {20 + width * 2, 49, width, 23};
    out.datedCaptionCell = {10, value.status.stale ? 75 : 80, box.width - 20, 12};
    if (value.status.stale) out.stale = widgetAgeCell(box);
  } else {
    out.message = widgetMessageCell(box, false);
    const auto state = datedState(value);
    if (state == PersonalCardState::Oversize || state == PersonalCardState::Unavailable) {
      out.message = widgetMessageCell(box, true);
      out.retryTarget = widgetRetryCell(box);
    }
  }
  return true;
}
}  // namespace booksync::widgets
