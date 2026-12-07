// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "WidgetActionReference.h"
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>

#include "ApprovedWidgetSamples.h"
#include "activities/Activity.h"
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/Achievements.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/WidgetHost.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace achievementsWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow publication{};
  AchievementWidget awards{};
  ClockStatus clock{};
  unsigned batches = 0, commands = 0;
  mutable unsigned reads = 0, awardReads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  ClockStatus clockStatus() const override { return clock; }
  AccountView accountView() const override {
    AccountView value;
    value.ticket = {7, 3};
    return value;
  }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {publication.publication, 1, true}; }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Unavailable;
  }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = publication;
  }
  void readAchievements(AchievementWidget& out) const override {
    ++awardReads;
    out = awards;
  }
  bool requestBatch(WindowBatchRequest b) override {
    ++batches;
    ++publication.publication;
    publication.windowCount = b.count;
    publication.count = 0;
    for (unsigned i = 0; i < b.count; ++i) {
      auto& span = publication.windows[i];
      span = {};
      span.request = b.windows[i];
      span.first = publication.count;
      span.bytes = sizeof(WindowSpan);
      span.availability =
          span.request.source == WindowSource::Unknown ? Availability::Unsupported : Availability::Ready;
      if (span.availability == Availability::Ready) {
        span.total = 7;
        span.count = 1;
        span.bytes += sizeof(BookRow);
        auto& row = publication.rows[publication.count++];
        row = {};
        std::snprintf(row.title.data(), row.title.size(), "Synthetic sibling book");
      }
    }
    return true;
  }
  void scene(unsigned index) {
    setenv("TZ", "UTC0", 1);
    tzset();
    page = {};
    page.revision = 1;
    page.cols = 2;
    page.rows = index == 8 ? 7 : 6;
    page.textOnly = std::strcmp(Layout::deviceClass(), "x3") == 0;
    page.count = page.textOnly ? 1 : 2;
    page.pages = 1;
    if (!page.textOnly) page.widgets[0] = {WidgetKind::Achievements, WindowSource::Unknown, 0, 0, 2, 1};
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    AchievementSummary saved;
    saved.availability = AchievementAvailability::Ready;
    saved.earned = 3;
    saved.total = 12;
    saved.progressKnown = true;
    saved.progress = 7;
    saved.threshold = 10;
    std::snprintf(saved.latest.data(), saved.latest.size(), "%s", approvedWidgetSamples::LatestAward);
    std::snprintf(saved.next.data(), saved.next.size(), "%s", approvedWidgetSamples::NextAward);
    std::snprintf(saved.unit.data(), saved.unit.size(), "days");
    std::snprintf(saved.awardedAt.data(), saved.awardedAt.size(), "2026-11-24T12:00:00Z");
    clock = {ClockEvidence::Synchronized, 1795867200, 0, {2026, 11, 28, 6, 12, 0, 0}};
    if (index == 1) saved.availability = AchievementAvailability::Empty;
    if (index == 2) saved.availability = AchievementAvailability::NotSaved;
    if (index == 3) saved.availability = AchievementAvailability::Off;
    if (index == 4) saved.availability = AchievementAvailability::Unsupported;
    if (index == 5 || index == 8) saved.availability = AchievementAvailability::Oversize;
    if (index == 6) saved.availability = AchievementAvailability::Unavailable;
    if (index == 7) saved.snapshotAt = 1795694400;
    if (index == 9) saved.earned = 0;
    if (index == 10) {
      saved.latest.fill(0);
      saved.next.fill(0);
      saved.awardedAt.fill(0);
      saved.progressKnown = false;
    }
    if (index == 11) {
      std::snprintf(saved.latest.data(), saved.latest.size(),
                    "A saved award with a much longer name than the compact column can show without an ellipsis");
      std::snprintf(saved.next.data(), saved.next.size(),
                    "A saved next achievement whose title is longer than this compact heading");
    }
    if (index == 12) clock = {};
    if (index == 13) saved.progressKnown = false;
    projectAchievements(saved, {7, 3}, clock, index == 7, awards);
    batches = reads = awardReads = commands = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_ACHIEVEMENTS_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0, scene = 0;
  if (frame++ == 0) {
    fixture.scene(scene);
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame == 20 && (scene == 5 || scene == 8) && !fixture.page.textOnly) {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      mappedInputManager.simulatorInjectTouchDown(420, 155);
      mappedInputManager.simulatorInjectTouchRelease(420, 155);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
  if (frame < 40) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    const unsigned expected = !fixture.page.textOnly && scene == 5 ? 2 : 1;
    if (fixture.batches != expected || fixture.reads != expected ||
        fixture.awardReads != (fixture.page.textOnly ? 0 : expected) || fixture.commands) {
      LOG_ERR("BSAW", "Achievements publication/input isolation failed: %u/%u/%u", fixture.batches, fixture.reads,
              fixture.awardReads);
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {
        "known", "empty", "not-saved",       "off",        "unsupported",   "oversize",        "unavailable", "stale",
        "small", "zero",  "missing-details", "long-names", "clock-unknown", "progress-unknown"};
    const auto path =
        std::filesystem::path(output) / (std::string(fixture.page.textOnly ? "x3-off" : names[scene]) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
  }
  if (fixture.page.textOnly || ++scene == 14) {
    LOG_INF("BSAW", "BookSync Achievements PASS: scenes=%u paint-io=0", fixture.page.textOnly ? 1 : 14);
    std::fflush(nullptr);
    widgetActionReference(output, "total.reference", "/ 12", BookSyncPresentation::Type::Body, 242, true, false, BOOKSYNC_BODY_FONT_ID);
    std::_Exit(0);
  }
  frame = 0;
  return true;
}
}  // namespace achievementsWidgetScenario
