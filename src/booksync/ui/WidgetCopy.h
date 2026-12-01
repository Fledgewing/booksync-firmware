// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <I18nKeys.h>

#include "booksync/ui/WidgetHost.h"
namespace booksync {
constexpr StrId lightUnsupportedCopy() { return StrId::STR_HOME_LIGHT_UNSUPPORTED; }
constexpr StrId homeFooterHint(bool touch) {
  return touch ? StrId::STR_HOME_TAP_CARD_COVER : StrId::STR_HOME_BUTTON_CARD_HINT;
}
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
