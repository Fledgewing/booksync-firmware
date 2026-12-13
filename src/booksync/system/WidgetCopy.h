// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <I18nKeys.h>

#include "booksync/interface/SyncWidget.h"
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
// The card Home says what to do next instead of a storage term. "Not saved
// yet" read as broken on device: on a fresh reader stats have no history,
// server lists need a first sync and Continue needs a first opened book.
constexpr StrId homeCardCopy(WidgetKind kind, WidgetState state) {
  if (state != WidgetState::Empty && state != WidgetState::NotSaved) return widgetStateCopy(state);
  switch (kind) {
    case WidgetKind::Continue:
      return StrId::STR_HOME_CARD_NO_BOOK_OPEN;
    case WidgetKind::Goal:
      return StrId::STR_HOME_CARD_GOAL_SYNC;
    case WidgetKind::Sync:
      return StrId::STR_HOME_CARD_NOT_SYNCED;
    case WidgetKind::Week:
    case WidgetKind::Streak:
    case WidgetKind::Year:
    case WidgetKind::Monthly:
    case WidgetKind::Today:
    case WidgetKind::Pages:
    case WidgetKind::Forecast:
    case WidgetKind::When:
    case WidgetKind::Records:
      return StrId::STR_HOME_CARD_READ_TO_START;
    case WidgetKind::Shelf:
    case WidgetKind::Browse:
    case WidgetKind::Library:
    case WidgetKind::Lists:
    case WidgetKind::Discover:
    case WidgetKind::Recommended:
      return state == WidgetState::NotSaved ? StrId::STR_HOME_CARD_SYNC_TO_LOAD : StrId::STR_HOME_CARD_NOTHING_YET;
    default:
      return StrId::STR_HOME_CARD_NOTHING_YET;
  }
}
// The card Home's Sync status line when no age is shown. A saved sync whose
// age cannot be told yet (the clock is not set) is still a finished sync: it
// says so, never "not connected" and never a widget error.
constexpr StrId homeSyncCardCopy(SyncIssue issue, TimeCardState state) {
  switch (issue) {
    case SyncIssue::ConnectingTunnel:
      return StrId::STR_SYNC_TUNNEL_CONNECTING;
    case SyncIssue::Unreachable:
      return StrId::STR_SYNC_CANNOT_REACH_SERVER;
    case SyncIssue::TunnelUnreachable:
      return StrId::STR_SYNC_TAILNET_UNREACHABLE;
    case SyncIssue::WifiFailed:
      return StrId::STR_SYNC_WIFI_FAILED;
    case SyncIssue::Interrupted:
      return StrId::STR_SYNC_INTERRUPTED;
    case SyncIssue::Memory:
      return StrId::STR_CATALOG_LOW_MEMORY;
    case SyncIssue::Quarantined:
      return StrId::STR_REFRESH_QUARANTINED;
    case SyncIssue::ServerBusy:
      return StrId::STR_SYNC_SERVER_NOT_READY;
    case SyncIssue::SignInRequired:
      return StrId::STR_ACCOUNT_SIGN_IN_AGAIN;
    case SyncIssue::ClockUnknown:
      if (state == TimeCardState::Ready) return StrId::STR_HOME_SYNC_COMPLETE;
      break;
    default:
      break;
  }
  switch (state) {
    case TimeCardState::Off:
      return widgetStateCopy(WidgetState::Off);
    case TimeCardState::Unsupported:
      return widgetStateCopy(WidgetState::Unsupported);
    case TimeCardState::Empty:
      return StrId::STR_HOME_CARD_NOT_SYNCED;
    case TimeCardState::NotSaved:
      return StrId::STR_HOME_SYNC_NOT_CONNECTED;
    default:
      return StrId::STR_HOME_WIDGET_DATA_ERROR;
  }
}
}  // namespace booksync
