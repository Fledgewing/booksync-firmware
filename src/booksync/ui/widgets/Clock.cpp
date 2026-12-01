#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/Clock.h"
namespace booksync::widgets {
bool Clock::layoutTime(const ClockWidget& timeValue, WidgetBox box, TimeDrawing& out) {
  auto status = timeValue.status;
  status.state = boundedClockCard(timeValue);
  if (!timeFrame(status, sizeof(timeValue), box, out)) return false;
  if (status.state != TimeCardState::Ready) return true;
  timeLine(out, TimeLine::Value, 10, 24, box.width - 20, 34);
  timeLine(out, TimeLine::Date, 10, 61, box.width - 20, 18);
  timeLine(out, TimeLine::TimeSource, 10, timeValue.status.stale ? 77 : box.height - 22, box.width - 20, 11);
  if (timeValue.status.stale) timeLine(out, TimeLine::Stale, 10, widgetAgeCell(box, 10, 10, 10).y, box.width - 20, 10);
  return true;
}
}  // namespace booksync::widgets
