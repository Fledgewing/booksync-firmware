// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/ui/WidgetHost.h"
namespace booksync {
struct WidgetFocusStyle {
  WidgetCell cell{};
  int width = 2, radius = 12;
};
constexpr bool widgetReadOnly(WidgetKind kind) {
  return (kind >= WidgetKind::Week && kind <= WidgetKind::Forecast) || kind == WidgetKind::YearAgo ||
         kind == WidgetKind::Buddy || kind == WidgetKind::Achievements || kind == WidgetKind::Moon ||
         kind == WidgetKind::Glyph || kind == WidgetKind::NextStop;
}
constexpr WidgetFocusStyle widgetFocusStyle(WidgetKind kind, WidgetState state, WidgetBox box, bool selected) {
  if (box.textOnly || box.touch || !selected || box.width < 24 || box.height < 24 ||
      (widgetReadOnly(kind) && state != WidgetState::Error && state != WidgetState::Oversize)) return {};
  // CSS outline: 2px, offset: 3px. The outer edge is five pixels beyond
  // the card; radius grows with that edge instead of becoming a square inset.
  return {{-5, -5, box.width + 10, box.height + 10}, 2, 13};
}
} // namespace booksync
