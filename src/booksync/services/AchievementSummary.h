// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>
#include <cstdint>
namespace booksync {
enum class AchievementAvailability : uint8_t { NotSaved, Ready, Empty, Off, Unsupported, Unavailable, Oversize };
// Normalized saved account facts. No transport, authorization, badge rules or
// native reading counters enter this value. The adapter owns wire decoding.
struct AchievementSummary {
  uint64_t earned = 0, total = 0, snapshotAt = 0;
  double progress = 0, threshold = 0;
  std::array<char, 321> latest{}, next{};
  std::array<char, 33> unit{};
  std::array<char, 41> awardedAt{};
  AchievementAvailability availability = AchievementAvailability::NotSaved;
  bool progressKnown = false;
  void clear(){earned=total=snapshotAt=0;progress=threshold=0;latest.fill(0);next.fill(0);unit.fill(0);awardedAt.fill(0);availability=AchievementAvailability::NotSaved;progressKnown=false;}
};
static_assert(sizeof(AchievementSummary) <= 800);
}  // namespace booksync
