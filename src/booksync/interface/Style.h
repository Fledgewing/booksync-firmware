// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Integer 1-bit equivalents of the pinned mockup CSS. Main actions use a
// 1.5px border (rounded to 2); widget controls retain their separate 1px border.
namespace BookSyncStyle {
constexpr int actionBorder = 2;
constexpr int widgetActionBorder = 1;
constexpr int widgetActionRadius = 23;
constexpr int cardRadius = 9;
enum class FocusKind { Action, SurfaceAction, WidgetAction, Card };
enum class ActionKind { Screen, Surface };
constexpr int surfaceActionBorder = 1; // F36c uses 1.2px rather than the main 1.5px.
constexpr int surfaceActionRadius = 24;
struct FocusOutline {
  int width, outset, radius;
};
constexpr FocusOutline focus(FocusKind kind, int radius, bool textDevice = false) {
  const int width = (kind == FocusKind::Action ? !textDevice : false) ? 3 : 2;
  const int gap = kind == FocusKind::Card || (kind == FocusKind::Action ? textDevice : false) ? 3 : 2;
  const int outset = width + gap;
  return {width, outset, radius > 0 ? radius + outset : 0};
}
constexpr int rowFocusWidth(bool textDevice) { return textDevice ? 2 : 3; }
}  // namespace BookSyncStyle
