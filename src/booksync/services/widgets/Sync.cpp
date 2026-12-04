// SPDX-License-Identifier: GPL-3.0-or-later
#include "Sync.h"

#include "booksync/services/Clock.h"
namespace booksync {
void projectSyncWidget(SyncInput input, TimeProjection options, SyncWidget& out) {
  out = {};
  out.scope = input.account.ticket;
  if (!startTimeCard(options, out.status, sizeof(out))) {
    out.canSync = options.enabled && options.availability == TimeCardState::Empty && input.account.available &&
                  input.account.selectedService && input.account.syncSupported && input.account.syncReady;
    return;
  }
  const auto& account = input.account;
  if (account.available && !account.syncSupported) {
    out.status.state = TimeCardState::Unsupported;
    out.issue = SyncIssue::Unsupported;
    return;
  }
  const bool connected = account.available && account.selectedService && account.syncSupported && account.syncReady &&
                         account.ticket.owner && account.ticket.epoch;
  if (connected && input.signInRequired) {
    out.status.state = TimeCardState::NotSaved;
    out.issue = SyncIssue::SignInRequired;
    return;
  }
  if (connected && (input.issue == SyncIssue::Unreachable || input.issue == SyncIssue::ServerBusy ||
                    input.issue == SyncIssue::ConnectingTunnel)) {
    out.status.state = TimeCardState::Empty;
    out.issue = input.issue;
    out.canSync = input.issue != SyncIssue::ConnectingTunnel;
    return;
  }
  const bool saved = input.checkKnown && input.resultOwner.owner && input.resultOwner.epoch &&
                     input.resultOwner.owner == account.ticket.owner && input.resultOwner.epoch == account.ticket.epoch;
  out.canSync = connected;
  if (!saved) {
    out.status.state = connected ? TimeCardState::Empty : TimeCardState::NotSaved;
    out.issue = connected ? SyncIssue::NoSavedResult : SyncIssue::NotConnected;
    return;
  }
  if (input.lastCheckUtc < 946684800ULL || input.lastCheckUtc > 4165516800ULL) {
    out.status.state = TimeCardState::Unavailable;
    out.canSync = false;
    return;
  }
  const auto clock = projectClock(input.clock.evidence, input.clock.utcSeconds, input.clock.local);
  if (!clock.hasDateTime() || clock.utcOffsetSeconds != input.clock.utcOffsetSeconds) {
    out.issue = SyncIssue::ClockUnknown;
    return;
  }
  if (input.lastCheckUtc > uint64_t(clock.utcSeconds)) {
    out.status.state = TimeCardState::Unavailable;
    out.canSync = false;
    return;
  }
  out.ageSeconds = uint64_t(clock.utcSeconds) - input.lastCheckUtc;
  out.ageKnown = true;
  out.issue = SyncIssue::NoIssue;
}
}  // namespace booksync
