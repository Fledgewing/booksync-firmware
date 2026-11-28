// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/PersonalWidgets.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct HighlightDrawing {
  WidgetCell title{}, passage{}, attribution{}, openTarget{}, message{}, stale{}, retryTarget{};
};
struct Highlight {
  static PersonalCardState highlightState(const HighlightWidget&);
  static auto layoutHighlight(const HighlightWidget&, WidgetBox, HighlightDrawing&) -> bool;
};
static_assert(sizeof(HighlightDrawing) <= 256);
}  // namespace booksync::widgets
