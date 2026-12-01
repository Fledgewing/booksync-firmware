// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "WidgetActionReference.h"
#include "CaptureTextReference.h"
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/Streak.h"
#include "booksync/services/widgets/Week.h"
#include "booksync/system/Bootstrap.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace statsWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow windowValue{};
  StatsWidgetBatch stats{};
  bool secondaryOversize = false;
  unsigned sizeIndex = 0;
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
    static constexpr uint16_t Minutes[] = {0, 0, 18, 24, 12, 30, 16};
    for (unsigned i = 0; i < 7; ++i) values.days[358 + i] = {uint64_t(Minutes[i]) * 60, true};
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
    if (scene == 10) values.bestStreak = {};
    if (scene == 11) {
      values.days[ReadingStats::Days - 7] = {};
      values.days[ReadingStats::Days - 6] = {};
    }
    projectWeek(values, options, stats.cards[0]);
    projectStreak(values, options, stats.cards[1]);
    if (scene == 6) {
      // Isolate each malformed payload so its sibling stays usable.
      ++stats.cards[secondaryOversize ? 1 : 0].bytes;
    }
    return true;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_STATS_WIDGET_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0, scene = 0;
  if (frame++ == 0) {
    fixture.page = {};
    fixture.page.rows = 6;
    fixture.page.revision = 1;  // Values change; the old activity may poll until queued replacement runs.
    fixture.page.textOnly = std::string_view(Layout::deviceClass()) == "x3";
    if (!fixture.page.textOnly) {
      fixture.page.count = 2;
      const uint8_t width = fixture.sizeIndex & 1 ? 2 : 1;
      const uint8_t height = fixture.sizeIndex & 2 ? 2 : 1;
      fixture.page.widgets[0] = {WidgetKind::Week, WindowSource::Unknown, 0, 0, width, height};
      fixture.page.widgets[1] = {WidgetKind::Streak,
                                 WindowSource::Unknown,
                                 uint8_t(width == 1 ? 1 : 0),
                                 uint8_t(width == 1 ? 0 : height),
                                 1,
                                 1};
    }
    fixture.scene = scene;
    fixture.batches = fixture.windowReads = fixture.statsReads = 0;
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (scene == 0 && !fixture.page.textOnly) {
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
    const char* names[] = {"known",    "empty", "not-saved",  "off",         "unsupported",  "stale",
                           "oversize", "error", "known-zero", "stale-empty", "best-unknown", "partial"};
    static constexpr const char* sizes[] = {"", "-wide", "-tall", "-expanded"};
    const auto path = std::filesystem::path(output) /
                      (std::string(scene == 6 && fixture.secondaryOversize ? "oversize-secondary" : names[scene]) +
                       sizes[fixture.sizeIndex] + ".pgm");
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) std::_Exit(4);
    std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
    std::fclose(file);
  }
  frame = 0;
  if (scene == 6 && !fixture.secondaryOversize) {
    fixture.secondaryOversize = true;
    return true;
  }
  fixture.secondaryOversize = false;
  if (++scene == 12) {
    if (!fixture.page.textOnly && ++fixture.sizeIndex < 4) {
      scene = 0;
      return true;
    }
    LOG_INF("BSW", "BookSync F40w week/streak PASS: twelve states at four sizes, one batch, X3 off");
    std::fflush(nullptr);
    if (!fixture.page.textOnly)
      widgetActionReference(output, "specimen-role.pgm", "days",
                            BookSyncPresentation::Type::Value, 256, false);
    if (!fixture.page.textOnly) {
      captureTextReference(output, "weekday.reference", "S", BookSyncPresentation::sansFace(8).id, 256, false);
      widgetActionReference(output, "off.reference", "Source off or widget hidden.", BookSyncPresentation::Type::Caption, 256, false, true);
      widgetActionReference(output, "unsupported.reference", "Unavailable from this source / device.", BookSyncPresentation::Type::Caption, 256, false, true);
      widgetActionReference(output, "oversize.reference", "Could not show this widget's data.", BookSyncPresentation::Type::Caption, 256, false, true);
      widgetActionReference(output, "empty.reference", "No reading saved this week.", BookSyncPresentation::Type::Caption, 256, false, true);
    }
    std::_Exit(0);
  }
  return true;
}
}  // namespace statsWidgetScenario
