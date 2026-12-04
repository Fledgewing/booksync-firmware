// SPDX-License-Identifier: GPL-3.0-or-later
#include "SyncRuntime.h"
namespace booksync {
bool SyncRuntime::same(DeliveryTicket a, DeliveryTicket b) { return a.owner == b.owner && a.epoch == b.epoch; }
bool SyncRuntime::eligible(const SyncContext& state) {
  return state.selected && state.credentials && state.activated && state.owner.owner && state.owner.epoch;
}
void SyncRuntime::observe(SyncContext state) {
  const bool ready = eligible(state);
  const bool newOwner = !same(current_.owner, state.owner);
  if (newOwner || ready != eligible(current_)) {
    pending_ = ready;
    scheduled_ = retrying_ = false;
    if (newOwner) signInRequired_ = backedOff_ = failed_ = false;
  }
  // A worker's own join is not a new external Wi-Fi opportunity.
  if (ready && state.wifi && !current_.wifi && !running_) pending_ = true;
  current_ = state;
}
bool SyncRuntime::request(DeliveryTicket owner) {
  if (!eligible(current_) || signInRequired_ || !same(owner, current_.owner)) return false;
  failed_ = false;
  pending_ = true;
  return true;
}
void SyncRuntime::cancelRequest() {
  pending_ = retrying_ = false;
  failed_ = true;  // Explicit Cancel holds both queued and active work until a new request.
  if (running_ && !canceled_) {
    if (ports_.cancel) ports_.cancel(ports_.context);
    canceled_ = true;
  }
}
void SyncRuntime::tick(SyncContext state) {
  observe(state);
  if (running_) {
    if ((!eligible(state) || !same(active_, state.owner) || state.reading) && !canceled_) {
      if (ports_.cancel) ports_.cancel(ports_.context);
      canceled_ = true;
    }
    const auto done = ports_.poll ? ports_.poll(ports_.context) : SyncCompletion::Pending;
    if (done == SyncCompletion::Pending) return;
    running_ = false;
    if (same(active_, state.owner)) {
      if (done == SyncCompletion::SignInRequired) signInRequired_ = true;
      // A failed attempt is visible until explicit Retry. Neither the timer nor
      // a Wi-Fi edge starts another unattended attempt (zero auto retries).
      if ((done == SyncCompletion::Unreachable || done == SyncCompletion::ServerBusy ||
           done == SyncCompletion::Memory || done == SyncCompletion::Quarantined) &&
          !canceled_)
        failed_ = true;
      if (done == SyncCompletion::RateLimited) {
        pending_ = backedOff_ = true;
        retry_ = state.now;
      }
    }
    if (done == SyncCompletion::More && eligible(state) && same(active_, state.owner)) {
      pending_ = true;
      retry_ = state.now;
      retrying_ = true;
    }
    return;
  }
  if (!eligible(state) || signInRequired_ || failed_) return;
  // Manual Sync and Wi-Fi changes may coalesce work, but cannot bypass a
  // server throttle. Unsigned subtraction also handles millis() wrap.
  if (backedOff_) {
    if (uint32_t(state.now - retry_) < BackoffMs) return;
    backedOff_ = false;
  }
  if (!scheduled_ || uint32_t(state.now - started_) >= PeriodMs) pending_ = true;
  if (!pending_ || state.reading || (retrying_ && uint32_t(state.now - retry_) < RetryMs)) return;
  if (!ports_.start || !ports_.start(ports_.context, state)) {
    retry_ = state.now;
    retrying_ = true;
    return;
  }
  active_ = state.owner;
  started_ = state.now;
  running_ = scheduled_ = true;
  pending_ = canceled_ = retrying_ = false;
}
}  // namespace booksync
