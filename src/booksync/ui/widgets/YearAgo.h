// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/PersonalWidgets.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct YearAgoDrawing {
  WidgetCell title{}, book{}, minutes{}, days{}, percent{}, datedCaptionCell{}, stale{}, message{}, retryTarget{};
};
struct YearAgo {
  static PersonalCardState datedState(const YearAgoWidget&);
  static uint8_t historicalPercent(const YearAgoWidget&);
  static auto layoutDated(const YearAgoWidget&, WidgetBox, YearAgoDrawing&) -> bool;
};
static_assert(sizeof(YearAgoDrawing) <= 256);
}  // namespace booksync::widgets
