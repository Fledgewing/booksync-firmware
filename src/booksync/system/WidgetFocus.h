// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/ui/WidgetHost.h"
#include "components/BookSyncStyle.h"
namespace booksync {
struct WidgetFocusStyle {
  WidgetCell cell{};
  int width = 2, radius = 12;
};
constexpr WidgetFocusStyle widgetActionFocus(WidgetCell cell, int radius) {
  const BookSyncStyle::FocusOutline f{BookSyncStyle::focus(BookSyncStyle::FocusKind::WidgetAction, radius)};
  return {
      {cell.x - f.outset, cell.y - f.outset, cell.width + 2 * f.outset, cell.height + 2 * f.outset}, f.width, f.radius};
}
constexpr bool widgetReadOnly(WidgetKind kind) {
  return (kind >= WidgetKind::Week && kind <= WidgetKind::Forecast) || kind == WidgetKind::YearAgo ||
         kind == WidgetKind::Buddy || kind == WidgetKind::Achievements || kind == WidgetKind::Moon ||
         kind == WidgetKind::Glyph || kind == WidgetKind::NextStop;
}
constexpr WidgetFocusStyle widgetFocusStyle(WidgetKind kind, WidgetState state, WidgetBox box, bool selected,
                                            bool dashboard = false) {
  const bool expandedYear = kind == WidgetKind::Year && box.height >= 180;
  if (box.textOnly || box.touch || !selected || box.width < 24 || box.height < 24 ||
      (!dashboard && !expandedYear && widgetReadOnly(kind) && state != WidgetState::Error && state != WidgetState::Oversize))
    return {};
  // CSS outline: 2px, offset: 3px. The outer edge is five pixels beyond
  // the card; radius grows with that edge instead of becoming a square inset.
  const BookSyncStyle::FocusOutline f{
      BookSyncStyle::focus(BookSyncStyle::FocusKind::Card, BookSyncStyle::cardRadius)};
  return {{-f.outset, -f.outset, box.width + 2 * f.outset, box.height + 2 * f.outset}, f.width, f.radius};
}
}  // namespace booksync
