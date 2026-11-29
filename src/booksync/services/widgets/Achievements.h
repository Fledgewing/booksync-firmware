// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Achievements.h"
#include "booksync/services/AchievementSummary.h"
namespace booksync {
void projectAchievements(const AchievementSummary&, DeliveryTicket, ClockStatus, bool, AchievementWidget&);
}  // namespace booksync
