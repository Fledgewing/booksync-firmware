// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/SyncWidget.h"
#include "booksync/services/SyncWork.h"
namespace booksync {
// What the worker observed besides its result. A sync attempt that the user
// did not cancel always ends with a visible issue unless it succeeded.
struct SyncAttemptFacts {
  bool userCanceled = false;       // Cancel/leave on the refresh screen: the user knows.
  bool wifiFailed = false;         // connect() could not join a saved network.
  bool tunnelUnreachable = false;  // A Tailscale address got no WireGuard session in time.
  bool withdrawn = false;          // The device took the network back (reader, Settings, memory); it retries.
};
constexpr SyncIssue syncIssueFor(SyncWorkResult result, SyncAttemptFacts facts) {
  if (result == SyncWorkResult::SignInRequired) return SyncIssue::SignInRequired;
  if (result == SyncWorkResult::ServerBusy) return SyncIssue::ServerBusy;
  if (result == SyncWorkResult::Memory) return SyncIssue::Memory;
  if (result == SyncWorkResult::Quarantined) return SyncIssue::Quarantined;
  if (result == SyncWorkResult::Complete || result == SyncWorkResult::More || result == SyncWorkResult::RateLimited)
    return SyncIssue::NoIssue;
  // Unreachable or Unavailable from here on.
  if (facts.userCanceled) return SyncIssue::NoIssue;
  if (facts.tunnelUnreachable) return SyncIssue::TunnelUnreachable;
  if (facts.wifiFailed) return SyncIssue::WifiFailed;
  // The foreground took the network back mid-run: a pause the runtime resumes,
  // not a failure. Checked after the two real failures so it never hides them.
  if (facts.withdrawn && result == SyncWorkResult::Unavailable) return SyncIssue::NoIssue;
  return result == SyncWorkResult::Unreachable ? SyncIssue::Unreachable : SyncIssue::Interrupted;
}
}  // namespace booksync
