// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/NextStop.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct NextStopDrawing {
  WidgetCell title{}, currentHeading{}, nextHeading{}, endHeading{}, current{}, next{}, endCaption{}, stale{}, message{},
      retryTarget{};
  int firstArrowX = 0, secondArrowX = 0;
};
struct NextStop {
  static auto routeBoxFits(WidgetBox) -> bool;
  static WidgetCell routeRetryCell(WidgetBox);
  static RouteCardState routeState(const NextStopWidget&);
  static auto layoutNextStop(const NextStopWidget&, WidgetBox, NextStopDrawing&) -> bool;
};
}  // namespace booksync::widgets
