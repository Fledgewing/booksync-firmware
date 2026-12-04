// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Delivery.h"
#include "booksync/interface/TimeWidgets.h"
namespace booksync {
enum class SyncIssue : uint8_t {
  NoIssue,
  NotConnected,
  NoSavedResult,
  ClockUnknown,
  SignInRequired,
  Unsupported,
  Unreachable,
  ServerBusy,
  ConnectingTunnel
};
struct SyncWidget {
  TimeCardStatus status{sizeof(SyncWidget)};
  DeliveryTicket scope{};
  uint64_t ageSeconds = 0;
  SyncIssue issue = SyncIssue::NotConnected;
  bool ageKnown = false, canSync = false;
};
static_assert(sizeof(SyncWidget) <= 48);
}  // namespace booksync
