#include <gtest/gtest.h>

#include "booksync/ui/widgets/Battery.h"
#include "booksync/ui/widgets/Clock.h"
#include "booksync/ui/widgets/Sync.h"
#include "booksync/ui/widgets/Word.h"
using namespace booksync;
TEST(WidgetDetails, BatteryKeepsCompactGaugeAndBothProvenanceRowsWhenStale) {
  BatteryWidgetValue v;
  v.state = StatsCardState::Ready;
  v.percentageKnown = true;
  v.percentage = 72;
  v.stale = true;
  widgets::BatteryDrawing d;
  ASSERT_TRUE(widgets::Battery::layoutBattery(v, {224, 108}, d));
  EXPECT_EQ(d.gauge.width, 42);
  EXPECT_EQ(d.gauge.height, 17);
  EXPECT_GT(d.source.width, 0);
  EXPECT_GT(d.saved.width, 0);
  EXPECT_LE(d.estimate.y + d.estimate.height, d.source.y);
  EXPECT_LE(d.source.y + d.source.height, d.saved.y);
}
TEST(WidgetDetails, ClockAndSyncKeepSourceAlongsideSavedAge) {
  ClockWidget clock;
  clock.status.stale = true;
  clock.status.state = TimeCardState::Ready;
  clock.reading = {ClockEvidence::Synchronized, 1795789920, 0, {2026, 11, 27, 5, 14, 32, 0}};
  widgets::TimeDrawing td;
  ASSERT_TRUE(widgets::Clock::layoutTime(clock, {224, 108}, td));
  bool source = false, age = false;
  for (unsigned n = 0; n < td.count; ++n) {
    source |= td.marks[n].line == widgets::TimeLine::TimeSource;
    age |= td.marks[n].line == widgets::TimeLine::Stale;
  }
  EXPECT_TRUE(source);
  EXPECT_TRUE(age);
  SyncWidget sync;
  sync.status.bytes = sizeof(sync);
  sync.status.state = TimeCardState::Ready;
  sync.status.stale = true;
  widgets::SyncDrawing sd;
  ASSERT_TRUE(widgets::Sync::layoutSync(sync, {224, 108}, sd));
  source = age = false;
  for (unsigned n = 0; n < sd.count; ++n) {
    source |= sd.marks[n].line == widgets::SyncLine::Check;
    age |= sd.marks[n].line == widgets::SyncLine::Stale;
  }
  EXPECT_TRUE(source);
  EXPECT_TRUE(age);
}
TEST(WidgetDetails, WordFooterAndLookupShareTheFullAttributionRow) {
  WordWidget word;
  word.state = StatsCardState::Ready;
  word.revision = 1;
  word.total = 1;
  word.word[0] = 'A';
  word.canLookup = true;
  widgets::WordDrawing d;
  ASSERT_TRUE(widgets::Word::layoutWord(word, {224, 108}, d));
  EXPECT_EQ(d.source.x, 10);
  EXPECT_EQ(d.source.width, 204);
  EXPECT_EQ(d.lookup.x, 10);
  EXPECT_EQ(d.lookup.width, 204);
}

#include "booksync/ui/widgets/QuickControls.h"
#include "booksync/ui/widgets/YearAgo.h"
TEST(WidgetDetails, WifiUsesApprovedRefreshSymbolAndChapterDoesNotInventPagePercent) {
  EXPECT_EQ(widgets::QuickControls::symbolIndex(0), widgets::QuickControls::symbolIndex(2));
  EXPECT_NE(widgets::QuickControls::symbolIndex(1), widgets::QuickControls::symbolIndex(2));
  YearAgoWidget value;
  value.stopKnown = true;
  value.stopIsChapter = true;
  value.stop = 4;
  value.pages = 20;
  EXPECT_EQ(widgets::YearAgo::historicalPercent(value), 255);
  value.percentKnown = true;
  value.percent = 42;
  EXPECT_EQ(widgets::YearAgo::historicalPercent(value), 42);
}

#include "booksync/ui/widgets/Highlight.h"
TEST(WidgetDetails, HighlightAttributionAndOpenShareOneInlineFooter) {
  HighlightWidget v;
  v.status.bytes = sizeof(v);
  v.status.state = PersonalCardState::Ready;
  v.status.total = 1;
  v.book.title[0] = 'B';
  v.passage[0] = 'Q';
  v.canOpen = true;
  v.book.key = {{9, 1, 0, 3}, 2};
  widgets::HighlightDrawing d;
  ASSERT_TRUE(widgets::Highlight::layoutHighlight(v, {456, 108}, d));
  EXPECT_EQ(d.attribution.width, 436);
  EXPECT_EQ(d.openTarget.x, d.attribution.x);
  EXPECT_LE(d.attribution.y + d.attribution.height, d.openTarget.y + d.openTarget.height);
}

#include "booksync/ui/widgets/Light.h"
TEST(WidgetDetails, UnsupportedLightRetainsItsSavedAgeInsideCard) {
  LightWidget value;
  value.status.bytes = sizeof(value);
  value.status.state = TimeCardState::Unsupported;
  value.hardwareAbsent = true;
  value.status.stale = true;
  value.status.ageDays = 2;
  widgets::LightDrawing d;
  ASSERT_TRUE(widgets::Light::layoutLight(value, {224, 108}, d));
  EXPECT_GT(d.stale.width, 0);
  EXPECT_LE(d.stale.y + d.stale.height, 100);
}

TEST(WidgetDetails, StaleLightReservesAgeWithoutShrinkingActionsOrTouchingMeter) {
  LightWidget v;
  v.status.state = TimeCardState::Ready;
  v.status.stale = true;
  for (int h : {104, 108, 224}) {
    widgets::LightDrawing d;
    ASSERT_TRUE(widgets::Light::layoutLight(v, {224, h}, d));
    EXPECT_GE(d.actions[0].y, d.title.y + d.title.height);
    EXPECT_EQ(d.actions[0].height, 50);
    EXPECT_LE(d.actions[0].y + d.actions[0].height + 3, d.meter.y);
    EXPECT_LE(d.meter.y + d.meter.height + 4, d.stale.y);
    EXPECT_LE(d.stale.y + d.stale.height, h - 8);
  }
}
