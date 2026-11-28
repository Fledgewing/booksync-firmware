// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "Delivery.h"
#include "booksync/interface/TimeWidgets.h"
namespace booksync {
enum class AchievementUnit : uint8_t { Unknown, Days, Pages, Books };
struct AchievementWidget {
  TimeCardStatus status{sizeof(AchievementWidget)};
  DeliveryTicket account{};
  uint64_t earned = 0, total = 0;
  double progress = 0, threshold = 0;
  std::array<char, 321> latest{}, next{};
  int16_t year = 0;
  uint8_t month = 0, day = 0;
  AchievementUnit unit = AchievementUnit::Unknown;
  bool progressKnown = false, dateKnown = false, ageKnown = false;
  void clear() {
    status = {sizeof(AchievementWidget)};
    account = {};
    earned = total = 0;
    progress = threshold = 0;
    latest.fill(0);
    next.fill(0);
    year = 0;
    month = day = 0;
    unit = AchievementUnit::Unknown;
    progressKnown = dateKnown = ageKnown = false;
  }
};
static_assert(sizeof(AchievementWidget) <= 896);
}  // namespace booksync
