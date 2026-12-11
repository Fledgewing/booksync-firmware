// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <I18nKeys.h>

#include "booksync/ui/WidgetHost.h"
namespace booksync {
constexpr StrId lightUnsupportedCopy() { return StrId::STR_HOME_LIGHT_UNSUPPORTED; }
// The Home footer names the current page only, centred in the footer band:
// no instructions and no Back (the maintainer's approved Home, 0.12).
struct HomeFooterSlot {
  int x, width;
};
constexpr HomeFooterSlot homeFooterSlot(int left, int width, int labelWidth) {
  const int clamped = labelWidth < 0 ? 0 : labelWidth > width ? width : labelWidth;
  return {left + (width - clamped) / 2, clamped};
}
// A Home status bar without a set clock shows this short placeholder.
constexpr StrId homeClockUnknownCopy() { return StrId::STR_HOME_CLOCK_UNKNOWN; }
// One semantic copy table for every Home renderer. Widget-specific empty and
// not-saved explanations and approved hardware reasons use their own keys.
constexpr StrId widgetStateCopy(WidgetState state) {
  switch (state) {
    case WidgetState::Loading:
      return StrId::STR_HOME_LOADING;
    case WidgetState::Empty:
      return StrId::STR_HOME_NO_BOOKS;
    case WidgetState::NotSaved:
      return StrId::STR_HOME_NOT_SAVED;
    case WidgetState::Off:
      return StrId::STR_HOME_SOURCE_OFF;
    case WidgetState::Unsupported:
      return StrId::STR_HOME_SOURCE_UNSUPPORTED;
    default:
      return StrId::STR_HOME_WIDGET_ERROR;
  }
}
}  // namespace booksync
