// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "booksync/interface/StatsWidgets.h"
namespace booksync {
struct WordWidget {
  std::array<char, 385> word{};
  uint64_t revision = 0;
  uint32_t total = 0, ageDays = 0;
  uint16_t bytes = sizeof(WordWidget);
  StatsCardState state = StatsCardState::NotSaved;
  bool stale = false, ageKnown = false, canLookup = false;
  void clear() {
    word.fill(0);
    revision = total = ageDays = 0;
    bytes = sizeof(WordWidget);
    state = StatsCardState::NotSaved;
    stale = ageKnown = canLookup = false;
  }
};
static_assert(sizeof(WordWidget) <= 432);
}  // namespace booksync
