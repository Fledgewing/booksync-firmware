// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Achievements.h"
#include "booksync/ui/WidgetHost.h"
namespace booksync::widgets {
struct AchievementDrawing {
  WidgetCell earnedCell{}, latestCell{}, nextCell{}, trackCell{}, sourceCell{}, savedCell{}, message{}, retryTarget{};
  uint8_t fillPercent = 0;
};
class Achievements {
 public:
  static TimeCardState awardState(const AchievementWidget&);
  static auto layoutAwards(const AchievementWidget&, WidgetBox, AchievementDrawing&) -> bool;
};
static_assert(sizeof(AchievementDrawing) <= 192);
}  // namespace booksync::widgets
