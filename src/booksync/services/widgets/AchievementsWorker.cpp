// SPDX-License-Identifier: GPL-3.0-or-later
#include "AchievementsWorker.h"
namespace booksync {
bool AchievementsWorker::tick(ServerAdapter* adapter, DeliveryTicket account, ClockStatus clock) {
  if (!active_) return false;
  const bool changed = account.owner != scope_.owner || account.epoch != scope_.epoch;
  if (changed) {
    scope_ = account;
    value_.clear();
    revision_ = UINT64_MAX;
    admitted_ = adapter && account.owner && account.epoch && adapter->requestAchievementSummary(account.owner);
  }
  const int64_t minute = clock.hasDateTime() ? clock.utcSeconds / 60 : INT64_MIN + 1;
  uint64_t revision = 0;
  bool stale = false;
  raw_.clear();
  const bool available = admitted_ && adapter->cachedAchievementSummary(account.owner, raw_, revision, stale);
  if (!changed && revision == revision_ && minute == minute_ && offset_ == clock.utcOffsetSeconds && stale == stale_)
    return false;
  revision_ = revision;
  minute_ = minute;
  offset_ = clock.utcOffsetSeconds;
  stale_ = stale;
  if (!account.owner || !account.epoch)
    value_.clear();
  else if (!available) {
    value_.clear();
    value_.status.state = TimeCardState::Unavailable;
  } else
    projectAchievements(raw_, account, clock, stale, value_);
  return true;
}
}  // namespace booksync
