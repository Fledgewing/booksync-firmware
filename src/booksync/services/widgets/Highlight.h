// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/PersonalWidgets.h"
#include "booksync/services/PersonalReading.h"
namespace booksync {
struct HighlightProjection {
  PersonalCardState availability = PersonalCardState::Ready;
  ReadingScope current{};
  uint32_t ageDays = 0;
  bool enabled = true, stale = false, ageKnown = false;
};
void projectHighlightWidget(const PersonalPick&, HighlightProjection, HighlightWidget&);
}  // namespace booksync
