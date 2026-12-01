// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CaptureTextReference.h"
#include "components/BookSyncPresentation.h"
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "ApprovedWidgetSamples.h"
#include "activities/Activity.h"
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/Calendar.h"
#include "booksync/system/Bootstrap.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace calendarWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow windowValue{};
  StatsWidgetBatch stats{};
  bool secondaryOversize = false;
  unsigned scene = 0, batches = 0;
  mutable unsigned windowReads = 0, statsReads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { std::_Exit(6); }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {windowValue.publication, 1, true}; }
  void readWindow(LibraryWindow& out) const override {
    ++windowReads;
    out = windowValue;
  }
  void readStatsWidgets(StatsWidgetBatch& out) const override {
    ++statsReads;
    out = stats;
  }
  bool requestBatch(WindowBatchRequest batch) override {
    ++batches;
    ++windowValue.publication;
    windowValue.windowCount = batch.count;
    for (unsigned i = 0; i < batch.count; ++i) {
      auto& span = windowValue.windows[i];
      span.request = batch.windows[i];
      span.availability = Availability::Ready;
      span.bytes = sizeof(WindowSpan);
    }
    stats.requested = batch.statsWidgets;
    static StatsSnapshot values;
    values.days.fill({0, true});
    values.firstDay = 20784 - ReadingStats::Days + 1;  // Synthetic Friday.
    static constexpr uint16_t Minutes[] = {0, 0, 20, 10, 25, 30, 15};
    for (unsigned i = 0; i < ReadingStats::Days; ++i) values.days[i] = {uint64_t(Minutes[i % 7]) * 60, true};
    values.streak = {5, true};
    values.bestStreak = {12, true};
    values.daysCoverage = values.streakCoverage = {ReadingOrigin::ThisReader, {}, 1, 100, true, true};
    StatsProjection options;
    if (scene == 1) {
      values.days.fill({0, true});
      values.streak = {0, true};
      values.bestStreak = {0, true};
    }
    if (scene == 9) {
      values.days.fill({0, true});
      values.streak = values.bestStreak = {0, true};
      options.stale = true;
      options.ageDays = 2;
    }
    if (scene == 8) {
      values.days.fill({0, true});
      values.streak = {0, true};
      values.bestStreak = {12, true};
    }
    if (scene == 2) {
      values.days.fill({});
      values.streak = {};
    }
    if (scene == 3) options.enabled = false;
    if (scene == 4) options.availability = StatsCardState::Unsupported;
    if (scene == 5) {
      options.stale = true;
      options.ageDays = 2;
    }
    if (scene == 7) options.availability = StatsCardState::Unavailable;
    if (scene == 8) {
      values.firstDay = 19783 - ReadingStats::Days + 1;  // Synthetic 2024 leap-year March 1.
      values.days.fill({0, true});
      values.days[363] = {7200, true};
    }
    projectYear(values, options, stats.cards[unsigned(StatsWidget::Year)], stats.year);
    projectMonthly(values, options, stats.cards[unsigned(StatsWidget::Monthly)], stats.months);
    if (scene == 0 || scene == 5) {
      auto& year = stats.cards[unsigned(StatsWidget::Year)];
      year.best = {257, true};
      year.hours = 186;
      stats.year.unknown = 9;
      stats.cards[unsigned(StatsWidget::Monthly)].hours = 36;
      stats.year.marks = approvedWidgetSamples::YearMarks;
      static constexpr uint8_t hours[] = {3, 4, 0, 2, 5, 3, 4, 2, 4, 6, 3, 0};
      for (unsigned month = 0; month < 12; ++month)
        stats.months.totals[month] = {uint64_t(hours[month]) * 3600, month != 2 && month != 11};
    }
    if (scene == 6) {
      // Isolate each malformed payload so its sibling stays usable.
      ++stats.cards[secondaryOversize ? unsigned(StatsWidget::Monthly) : unsigned(StatsWidget::Year)].bytes;
    }
    return true;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_CALENDAR_WIDGET_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0, scene = 0;
  static bool expandedFocus = false;
  if (frame++ == 0) {
    fixture.page = {};
    fixture.page.rows = 6;
    fixture.page.revision = 1;  // Values change; the old activity may poll until queued replacement runs.
    fixture.page.textOnly = std::string_view(Layout::deviceClass()) == "x3";
    if (!fixture.page.textOnly) {
      fixture.page.count = 3;
      fixture.page.widgets[0] = {WidgetKind::Year, WindowSource::Unknown, 0, 0, 2, 1};
      fixture.page.widgets[1] = {WidgetKind::Monthly, WindowSource::Unknown, 0, 1, 2, 1};
      fixture.page.widgets[2] = {WidgetKind::Year, WindowSource::Unknown, 0, 2, 2, 2};
      if (expandedFocus) {
        // Same spatial page, with the specimen target as the initial selection.
        const auto compact = fixture.page.widgets[0];
        fixture.page.widgets[0] = fixture.page.widgets[2];
        fixture.page.widgets[2] = compact;
      }
    }
    fixture.scene = scene;
    fixture.batches = fixture.windowReads = fixture.statsReads = 0;
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (scene == 0 && !expandedFocus && !fixture.page.textOnly) {
    if (frame == 15 || frame == 25) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    if (frame == 20)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  }
  if (frame < 35) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    const bool x3 = fixture.page.textOnly;
    if (fixture.batches != (x3 ? 0 : 1) || fixture.windowReads != (x3 ? 0 : 1) || fixture.statsReads != (x3 ? 0 : 1)) {
      LOG_ERR("BSW", "Stats scene %u has batch/window/stats counts %u/%u/%u", scene, fixture.batches,
              fixture.windowReads, fixture.statsReads);
      std::fflush(nullptr);
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    const char* names[] = {"known", "empty",    "not-saved", "off",       "unsupported",
                           "stale", "oversize", "error",     "leap-year", "stale-empty"};
    const auto path =
        std::filesystem::path(output) /
        (std::string(scene == 6 && fixture.secondaryOversize ? "oversize-secondary" : names[scene]) +
         (expandedFocus ? "-expanded-focused" : "") + ".pgm");
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) std::_Exit(4);
    std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
    std::fclose(file);
    if (!x3 && scene == 0)
      captureTextReference(output, "month-label.reference", "J", BookSyncPresentation::sansFace(8).id, 256, false);
  }
  frame = 0;
  if (!fixture.page.textOnly && (scene == 0 || scene == 5) && !expandedFocus) {
    expandedFocus = true;
    return true;
  }
  expandedFocus = false;
  if (scene == 6 && !fixture.secondaryOversize) {
    fixture.secondaryOversize = true;
    return true;
  }
  fixture.secondaryOversize = false;
  if (++scene == 10) {
    LOG_INF("BSW", "BookSync F40w year/month PASS: ten states, one batch, X3 off");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace calendarWidgetScenario
