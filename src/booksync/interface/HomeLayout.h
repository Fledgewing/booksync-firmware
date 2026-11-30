// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "booksync/interface/Models.h"
#include "booksync/interface/StatsWidgets.h"
#include "booksync/interface/WidgetBuild.h"
namespace booksync {
constexpr uint8_t HomeWidgets = LibraryBatchRequests;
enum class WidgetKind : uint8_t {
  Continue,
  Shelf,
  Browse,
  Week,
  Streak,
  Year,
  Monthly,
  Today,
  Pages,
  When,
  Records,
  Goal,
  Forecast,
  Clock,
  Moon,
  Battery,
  YearAgo,
  Achievements,
  Dust,
  Glyph,
  Word,
  Buddy,
  Highlight,
  Sync,
  Light,
  QuickControls,
  NextStop,
  Library,
  Lists,
  Discover,
  Recommended,
  Count
};
constexpr bool widgetBuilt(WidgetKind kind) {
  switch (kind) {
    case WidgetKind::Continue:
      return BOOKSYNC_WIDGET_CONTINUE;
    case WidgetKind::Shelf:
      return BOOKSYNC_WIDGET_SHELF;
    case WidgetKind::Browse:
      return BOOKSYNC_WIDGET_BROWSE;
    case WidgetKind::Week:
      return BOOKSYNC_WIDGET_WEEK;
    case WidgetKind::Streak:
      return BOOKSYNC_WIDGET_STREAK;
    case WidgetKind::Year:
      return BOOKSYNC_WIDGET_YEAR;
    case WidgetKind::Monthly:
      return BOOKSYNC_WIDGET_MONTHLY;
    case WidgetKind::Today:
      return BOOKSYNC_WIDGET_TODAY;
    case WidgetKind::Pages:
      return BOOKSYNC_WIDGET_PAGES;
    case WidgetKind::When:
      return BOOKSYNC_WIDGET_WHEN;
    case WidgetKind::Records:
      return BOOKSYNC_WIDGET_RECORDS;
    case WidgetKind::Goal:
      return BOOKSYNC_WIDGET_GOAL;
    case WidgetKind::Forecast:
      return BOOKSYNC_WIDGET_FORECAST;
    case WidgetKind::Clock:
      return BOOKSYNC_WIDGET_CLOCK;
    case WidgetKind::Moon:
      return BOOKSYNC_WIDGET_MOON;
    case WidgetKind::Battery:
      return BOOKSYNC_WIDGET_BATTERY;
    case WidgetKind::YearAgo:
      return BOOKSYNC_WIDGET_YEAR_AGO;
    case WidgetKind::Achievements:
      return BOOKSYNC_WIDGET_ACHIEVEMENTS;
    case WidgetKind::Dust:
      return BOOKSYNC_WIDGET_DUST;
    case WidgetKind::Glyph:
      return BOOKSYNC_WIDGET_GLYPH;
    case WidgetKind::Word:
      return BOOKSYNC_WIDGET_WORD;
    case WidgetKind::Buddy:
      return BOOKSYNC_WIDGET_BUDDY;
    case WidgetKind::Highlight:
      return BOOKSYNC_WIDGET_HIGHLIGHT;
    case WidgetKind::Sync:
      return BOOKSYNC_WIDGET_SYNC;
    case WidgetKind::Light:
      return BOOKSYNC_WIDGET_LIGHT;
    case WidgetKind::QuickControls:
      return BOOKSYNC_WIDGET_QUICK_CONTROLS;
    case WidgetKind::NextStop:
      return BOOKSYNC_WIDGET_NEXT_STOP;
    case WidgetKind::Library:
      return BOOKSYNC_WIDGET_LIBRARY;
    case WidgetKind::Lists:
      return BOOKSYNC_WIDGET_LISTS;
    case WidgetKind::Discover:
      return BOOKSYNC_WIDGET_DISCOVER;
    case WidgetKind::Recommended:
      return BOOKSYNC_WIDGET_RECOMMENDED;
    default:
      return false;
  }
}
constexpr bool isStatsWidget(WidgetKind kind) {
  return kind == WidgetKind::Week || kind == WidgetKind::Streak || kind == WidgetKind::Year ||
         kind == WidgetKind::Monthly || kind == WidgetKind::Today || kind == WidgetKind::Pages ||
         kind == WidgetKind::When || kind == WidgetKind::Records || kind == WidgetKind::Goal ||
         kind == WidgetKind::Forecast;
}
constexpr StatsWidget statsWidgetKind(WidgetKind kind) {
  return kind == WidgetKind::Week      ? StatsWidget::Week
         : kind == WidgetKind::Streak  ? StatsWidget::Streak
         : kind == WidgetKind::Year    ? StatsWidget::Year
         : kind == WidgetKind::Monthly ? StatsWidget::Monthly
         : kind == WidgetKind::Today   ? StatsWidget::Today
         : kind == WidgetKind::Pages   ? StatsWidget::Pages
         : kind == WidgetKind::When    ? StatsWidget::When
         : kind == WidgetKind::Records ? StatsWidget::Records
         : kind == WidgetKind::Goal    ? StatsWidget::Goal
                                       : StatsWidget::Forecast;
}
inline bool isTimeWidget(WidgetKind kind) {
  return kind == WidgetKind::Clock || kind == WidgetKind::Moon || kind == WidgetKind::Glyph;
}
struct WidgetPlacement {
  WidgetKind kind = WidgetKind::Continue;
  WindowSource source = WindowSource::Recent;
  uint8_t x = 0, y = 0, w = 2, h = 2, style = 0;
#if BOOKSYNC_WIDGET_SMART_SCOPE
  uint64_t scopeId = 0;
#endif
};
enum class HomePreset : uint8_t { Custom, Home, Library, Stats };
// Worker-projected installed widgets only. Unknown instances remain in storage.
struct HomePage {
  std::array<WidgetPlacement, HomeWidgets> widgets{};
  std::array<uint16_t, 12> reserved{};  // Unknown visible instances still own their cells.
  std::array<char, 81> title{};         // User-provided page name; empty uses the translated Home label.
  uint32_t revision = 0;
  bool textOnly = false;
  uint8_t page = 0, pages = 1, cols = 2, rows = 7, count = 0;
  HomePreset preset = HomePreset::Custom;
};
}  // namespace booksync
