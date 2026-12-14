// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Library.h"
namespace booksync {
enum class WidgetState : uint8_t { Loading, Known, Empty, NotSaved, Unsupported, Error, Oversize, Off };
struct WidgetView {
  WidgetState viewState = WidgetState::Loading;
  const BookRow* rows = nullptr;
  uint32_t total = 0;
  uint16_t count = 0;
  bool stale = false;
  uint32_t ageDays = 0;
  bool ageKnown = false;
  const FileAvailability* files = nullptr;
  uint16_t year = 0;
  const char* scopeCaption = nullptr;
};
struct WidgetBox {
  int width = 0, height = 0, line = 0;
  bool textOnly = false, touch = false;
  uint8_t titleLines = 1;
  uint8_t spanW = 0, spanH = 0;
};
struct WidgetCell {
  int x = 0, y = 0, width = 0, height = 0;
  bool cover = false, progress = false;
};
static_assert(sizeof(WidgetCell) <= 32);
// One activity-owned payload reused across publications; widgets borrow const
// spans. No query, I/O, allocation or intent dispatch from view()/paint.
class WidgetHost {
 public:
  explicit WidgetHost(Library& library) : library_(library) {}
  auto enter(uint8_t page = 0) -> void;
  auto pollWidgets() -> bool;  // Main loop under RenderLock, outside paint.
  WidgetView view(uint8_t widget) const;
  const BatteryWidgetValue* batteryCard(uint8_t widget) const;
  const YearAgoWidget* yearAgoCard(uint8_t widget) const;
  const AchievementWidget* achievementCard(uint8_t widget) const;
  const WordWidget* wordCard(uint8_t widget) const;
  const BuddyWidget* buddyCard(uint8_t widget) const;
  const HighlightWidget* highlightCard(uint8_t widget) const;
  const NextStopWidget* nextStopCard(uint8_t widget) const;
  const StatsCard* statsCard(uint8_t widget) const;
  const StatsYear* statsYear(uint8_t widget) const;
  const StatsMonths* statsMonths(uint8_t widget) const;
  const StatsHours* statsHours(uint8_t widget) const;
  const StatsRecords* statsRecords(uint8_t widget) const;
  const StatsGoal* statsGoal(uint8_t widget) const;
  const StatsForecast* statsForecast(uint8_t widget) const;
  const DustWidget* dustCard(uint8_t widget) const;
  const SyncWidget* syncCard(uint8_t widget) const;
  const QuickControlsWidget* controlsCard(uint8_t widget) const;
  const LightWidget* lightCard(uint8_t widget) const;
  const ClockWidget* clockCard(uint8_t widget) const;
  const MoonWidget* moonCard(uint8_t widget) const;
  const GlyphWidget* glyphCard(uint8_t widget) const;
  auto widgetCell(uint8_t widget, WidgetBox itemBox, uint8_t itemIndex, WidgetCell& itemCell) const -> bool;
  uint8_t widgetRows(uint8_t widget, WidgetBox itemBox) const;
  uint8_t hitWidgetRow(uint8_t widget, WidgetBox itemBox, int x, int y) const;
  auto retryWidget(uint8_t widget) -> bool;
  CommandStatus dispatchWidget(uint8_t widget, uint8_t itemIndex = 0, bool fullRefresh = false);
  const ContinueValues& continueValues() const { return data_.resume; }
  const LibraryWidgetValues& libraryValues() const { return data_.librarySummary; }
  const ListsWidgetValues& listsValues(uint8_t widget) const {
    return widget < page_.count && page_.widgets[widget].w >= 2 && page_.widgets[widget].h >= 2 ? data_.expandedLists
                                                                                                : data_.savedLists;
  }
  const HomePage& page() const { return page_; }

 private:
  Library& library_;
  HomePage page_{};
  LibraryWindow data_{};
#if BOOKSYNC_WIDGET_NEXT_STOP
  NextStopWidget route_{};
#endif
#if BOOKSYNC_WIDGET_STATS
  StatsWidgetBatch stats_{};
#endif
#if BOOKSYNC_WIDGET_BATTERY
  BatteryWidgetValue battery_{};
#endif
#if BOOKSYNC_WIDGET_YEAR_AGO || BOOKSYNC_WIDGET_HIGHLIGHT
  PersonalWidgetBatch personal_{};
#endif
#if BOOKSYNC_WIDGET_WORD
  WordWidget word_{};
#endif
#if BOOKSYNC_WIDGET_BUDDY
  BuddyWidget buddy_{};
#endif
#if BOOKSYNC_WIDGET_STATS || BOOKSYNC_WIDGET_ACHIEVEMENTS || BOOKSYNC_WIDGET_YEAR_AGO
  DeliveryTicket statsAccount_{};
#endif
#if BOOKSYNC_WIDGET_CLOCK || BOOKSYNC_WIDGET_MOON || BOOKSYNC_WIDGET_GLYPH
  TimeWidgetBatch time_{};
#endif
#if BOOKSYNC_WIDGET_ACHIEVEMENTS
  AchievementWidget achievements_{};
  DeliveryTicket achievementAccount_{};
#endif
#if BOOKSYNC_WIDGET_DUST
  DustWidget dust_{};
#endif
#if BOOKSYNC_WIDGET_YEAR_AGO || BOOKSYNC_WIDGET_HIGHLIGHT
  DeliveryTicket personalScope_{};
#endif
#if BOOKSYNC_WIDGET_SYNC
  SyncWidget sync_{};
  bool syncPublished_ = false;
#endif
#if BOOKSYNC_WIDGET_QUICK_CONTROLS || BOOKSYNC_WIDGET_LIGHT
  DeviceWidgetBatch deviceCards_{};
#endif
  WindowBatchRequest batch_{};
  uint8_t wanted_ = 0;
  bool pending_ = true, accepted_ = false;
};
// One host owns the fixed Library, stats and time batches.
// Combined storage remains bounded; no per-widget allocation.
WidgetView boundedWidget(const LibraryWindow&, const WindowSpan&, WindowRequest);
}  // namespace booksync
static_assert(sizeof(booksync::WidgetHost) <= 20 * 1024);
