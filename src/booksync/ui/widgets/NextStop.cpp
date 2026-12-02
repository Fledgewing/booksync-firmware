#include "booksync/ui/WidgetChrome.h"
// SPDX-License-Identifier: GPL-3.0-or-later
#include "booksync/ui/widgets/NextStop.h"
namespace booksync::widgets {
bool NextStop::routeBoxFits(WidgetBox box) { return !box.textOnly && box.width >= 350 && box.height >= 104; }
WidgetCell NextStop::routeRetryCell(WidgetBox box) { return routeBoxFits(box) ? widgetRetryCell(box) : WidgetCell{}; }
RouteCardState NextStop::routeState(const NextStopWidget& routeValue) {
  if (routeValue.bytes > sizeof(routeValue)) return RouteCardState::Oversize;
  if (routeValue.bytes != sizeof(routeValue) || routeValue.state > RouteCardState::Oversize)
    return RouteCardState::Unavailable;
  if (routeValue.state == RouteCardState::Ready &&
      (!routeValue.revision || !routeValue.current[0] || routeValue.current.back() || routeValue.next.back() ||
       !routeValue.chapter || routeValue.chapter > 4096 || routeValue.remaining > 4096 - routeValue.chapter ||
       (routeValue.remaining && !routeValue.next[0]) || (routeValue.nextKnown && routeValue.nextSeconds > 7776000) ||
       (routeValue.endKnown && routeValue.endSeconds > 7776000)))
    return RouteCardState::Unavailable;
  return routeValue.state;
}
bool NextStop::layoutNextStop(const NextStopWidget& routeValue, WidgetBox box, NextStopDrawing& out) {
  out = {};
  if (!routeBoxFits(box)) return false;
  out.title = {10, 6, box.width - 42, 18};
  const auto state = routeState(routeValue);
  if (state == RouteCardState::Ready) {
    const int width = (box.width - 66) / 3;
    const int x2 = 10 + width + 32, x3 = x2 + width + 32;
    out.currentHeading = {10, 47, width, 14};
    out.nextHeading = {x2, 38, width, 14};
    out.endHeading = {x3, 47, box.width - x3 - 10, 14};
    out.current = {10, 63, width, 18};
    out.next = {x2, 53, width, 34};
    out.endCaption = {x3, 63, box.width - x3 - 10, 18};
    out.firstArrowX = 10 + width + 13;
    out.secondArrowX = x2 + width + 13;
    if (routeValue.stale) out.stale = widgetAgeCell(box, 10, 10, 14);
  } else {
    out.message = widgetMessageCell(box, false);
    if (state == RouteCardState::Unavailable || state == RouteCardState::Oversize) {
      out.message = widgetMessageCell(box, true);
      out.retryTarget = routeRetryCell(box);
    }
  }
  return true;
}
}  // namespace booksync::widgets
