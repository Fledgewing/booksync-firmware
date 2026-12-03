// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Library.h"
class GfxRenderer;
class MappedInputManager;
namespace booksync {
struct SeriesHeaderStatus {
  uint8_t hour = 0, minute = 0, percent = 0;
  bool timeKnown = false, batteryKnown = false;
  bool operator!=(const SeriesHeaderStatus& other) const {
    return hour != other.hour || minute != other.minute || percent != other.percent || timeKnown != other.timeKnown ||
           batteryKnown != other.batteryKnown;
  }
};
static_assert(sizeof(SeriesHeaderStatus) <= 8);
// Cached Library values only. Read on the foreground loop, never during paint.
SeriesHeaderStatus readSeriesHeaderStatus(const Library&);
void drawSeriesHeaderStatus(GfxRenderer&, int x, int y, int width, const SeriesHeaderStatus&);
// Explicit existing Library/reader caller seam. Push/pop preserves its context.
void showSeries(GfxRenderer&, MappedInputManager&, Library&, const char* key, BookKey current = {},
                bool currentKnown = false);
// Shared approved grouped-Series preview header; callers own existing navigation.
void drawSeriesGroupHeader(GfxRenderer&, int x, int y, int width, const char* title, uint32_t total);
#ifdef SIMULATOR
uint32_t seriesPaints();
bool seriesScenarioCountControls();
bool seriesScenarioQueueBack();
void seriesScenarioGeometry(const char* path);
void seriesScenarioBeginGeometry();
void seriesScenarioBack();
bool seriesScenarioInvariant();  // Caller holds RenderLock after a completed paint.
int seriesScenarioScene();       // -1 after Back has retired the foreground owner.
void seriesScenarioBegin(bool count = false, const char* typed = nullptr);
#endif
}  // namespace booksync
