// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "TimeProjection.h"
#include "booksync/interface/AccountView.h"
#include "booksync/interface/SyncWidget.h"
namespace booksync {
struct SyncInput {
  AccountView account{};
  ClockStatus clock{};
  DeliveryTicket resultOwner{};
  uint64_t lastCheckUtc = 0;
  bool checkKnown = false;
  bool signInRequired = false;
  SyncIssue issue = SyncIssue::NoIssue;
};
void projectSyncWidget(SyncInput, TimeProjection, SyncWidget&);
}  // namespace booksync
