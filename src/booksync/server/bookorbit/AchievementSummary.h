// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string_view>

#include "booksync/services/AchievementSummary.h"
namespace booksync::server {
struct AchievementSummaryInput {
  int (*read)(void*, char*, size_t) = nullptr;
  void* context = nullptr;
};
AchievementAvailability decodeAchievementSummary(AchievementSummaryInput, AchievementSummary&);
// Worker-only optional-field decoder for the existing authorized dashboard.
// A bounded fallible workspace is released before Library publication.
AchievementAvailability decodeAchievementSummary(std::string_view, AchievementSummary&);
}  // namespace booksync::server
