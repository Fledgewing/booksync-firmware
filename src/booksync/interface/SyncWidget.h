// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Delivery.h"
#include "booksync/interface/TimeWidgets.h"
namespace booksync {
// Main-loop published service state; acceptance alone is not completion.
enum class SyncStatus : uint8_t { Idle, Waiting, Running, Complete, Failed };
enum class SyncIssue : uint8_t {
  NoIssue,
  NotConnected,
  NoSavedResult,
  ClockUnknown,
  SignInRequired,
  Unsupported,
  Unreachable,
  ServerBusy,
  Memory,
  Quarantined,
  ConnectingTunnel
};
constexpr bool syncRetryAvailable(SyncIssue issue) {
  return issue == SyncIssue::Unreachable || issue == SyncIssue::ServerBusy || issue == SyncIssue::Memory ||
         issue == SyncIssue::Quarantined;
}
struct SyncWidget {
  TimeCardStatus status{sizeof(SyncWidget)};
  DeliveryTicket scope{};
  uint64_t ageSeconds = 0;
  SyncIssue issue = SyncIssue::NotConnected;
  bool ageKnown = false, canSync = false;
};
static_assert(sizeof(SyncWidget) <= 48);
}  // namespace booksync
