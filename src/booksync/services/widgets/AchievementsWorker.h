// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Achievements.h"
#include "booksync/services/ServerAdapter.h"
namespace booksync {
class AchievementsWorker {
 public:
  void begin() {
    active_ = true;
    admitted_ = false;
    scope_ = {};
    revision_ = UINT64_MAX;
    minute_ = INT64_MIN;
    value_.clear();
  }
  void retire() {
    active_ = false;
    admitted_ = false;
    scope_ = {};
    value_.clear();
  }
  bool tick(ServerAdapter*, DeliveryTicket, ClockStatus);
  const AchievementWidget& value() const { return value_; }

 private:
  AchievementSummary raw_{};
  AchievementWidget value_{};
  DeliveryTicket scope_{};
  uint64_t revision_ = UINT64_MAX;
  int64_t minute_ = INT64_MIN;
  int32_t offset_ = 0;
  bool active_ = false, stale_ = false, admitted_ = false;
};
static_assert(sizeof(AchievementsWorker) <= 2048);
}  // namespace booksync
