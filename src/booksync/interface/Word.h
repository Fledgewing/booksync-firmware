// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <array>

#include "booksync/interface/StatsWidgets.h"
#include "booksync/interface/WidgetBuild.h"
namespace booksync {
struct WordWidget {
  std::array<char, 385> word{};
  uint64_t revision = 0;
  uint32_t total = 0, ageDays = 0;
  uint16_t bytes = sizeof(WordWidget);
  StatsCardState state = StatsCardState::NotSaved;
  bool stale = false, ageKnown = false, canLookup = false;
#if BOOKSYNC_WIDGET_WORD
  // Optional cached context supplied by the Library plugin for this exact word.
  // Empty fields mean unknown: UI uses the lookup-source fallback, never invented context.
  std::array<char, 160> definition{};
  std::array<char, 64> origin{};
#endif
  void clear() {
    word.fill(0);
#if BOOKSYNC_WIDGET_WORD
    definition.fill(0);
    origin.fill(0);
#endif
    revision = total = ageDays = 0;
    bytes = sizeof(WordWidget);
    state = StatsCardState::NotSaved;
    stale = ageKnown = canLookup = false;
  }
};
static_assert(sizeof(WordWidget) <= (BOOKSYNC_WIDGET_WORD ? 656 : 432));
}  // namespace booksync
