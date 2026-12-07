// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CaptureTextReference.h"
#include "WidgetActionReference.h"
#include <Logging.h>
#include "booksync/interface/DeviceMetrics.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/Forecast.h"
#include "booksync/services/widgets/Goal.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/EditorAddRemove.h"
#include "components/UITheme.h"
#include "fontIds.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace goalWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow windowValue{};
  StatsWidgetBatch stats{};
  bool secondaryOversize = false;
  unsigned scene = 0, batches = 0;
  bool selectedLast = false;
  CommandStatus editLayout(LayoutEdit request) override {
    if (scene != 11 || request.kind != LayoutEditKind::Add || request.widget != WidgetKind::Forecast) std::_Exit(7);
    selectedLast = true;
    return CommandStatus::Unavailable;
  }
  mutable unsigned windowReads = 0, statsReads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  AccountView accountView() const override {
    AccountView value;
    value.ticket = {7, 2};
    return value;
  }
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
    static ReadingForecast forecast;
    values.firstDay = 20785 - ReadingStats::Days + 1;
    values.finished = {18, true};
    values.target = {24, true};
    values.year = {2026, true};
    values.goalCoverage = values.finishedCoverage = {ReadingOrigin::Account, {7, 2}, 1, 100, true, true};
    StatsProjection options;
    options.provenance.owner = 7;
    options.provenance.accountEpoch = 2;
    options.today = 20785;
    forecast.current.identityKnown = true;
    forecast.current.key.provenance = options.provenance;
    forecast.observed = forecast.current.key;
    forecast.measuredVisits = 5;
    forecast.matchingEdition = true;
    forecast.card.progress = {36, true};
    forecast.card.timeLeft = {7920, true};
    forecast.card.finishDay = {20786, true};
    forecast.card.timeLeftCoverage = {ReadingOrigin::ThisReader, {}, 1, 100, true, true};
    forecast.card.progressCoverage = forecast.card.finishDayCoverage = forecast.card.timeLeftCoverage;
    std::snprintf(forecast.current.title.data(), forecast.current.title.size(), "The Orchard Map");
    if (scene == 1 || scene == 9) {
      values.target.value = 0;
      forecast.card.progress.value = 100;
    }
    if (scene == 2) {
      values.target.known = false;
      forecast.measuredVisits = 4;
    }
    if (scene == 3) options.enabled = false;
    if (scene == 4) options.availability = StatsCardState::Unsupported;
    if (scene == 5 || scene == 9) {
      options.stale = true;
      options.ageDays = 2;
    }
    if (scene == 7) options.availability = StatsCardState::Unavailable;
    if (scene == 8) {
      values.finished = {0, true};
      forecast.card.finishDay.known = false;
    }
    if (scene == 10) {
      values.finishedCoverage.scope.epoch = 1;
      forecast.observed.ordinal++;
    }
    projectGoal(values, options, stats.cards[unsigned(StatsWidget::Goal)], stats.goal);
    if (scene == 1) {
      forecast.card.progress = {36, true};
      forecast.measuredVisits = 4;
    }
    projectForecast(forecast, options, stats.cards[unsigned(StatsWidget::Forecast)], stats.forecast);
    if (scene == 6) {
      // Isolate each malformed payload so its sibling stays usable.
      ++stats.cards[secondaryOversize ? unsigned(StatsWidget::Forecast) : unsigned(StatsWidget::Goal)].bytes;
    }
    return true;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_GOAL_WIDGET_CAPTURES");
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
      fixture.page.widgets[0] = {WidgetKind::Goal, WindowSource::Unknown, 0, 0, 1, 1};
      fixture.page.widgets[1] = {WidgetKind::Forecast, WindowSource::Unknown, 1, 0, 1, 1};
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
  if (scene == 11 && !fixture.page.textOnly) {
    // Add positions differ from persisted kind IDs once legacy Browse is replaced.
    EditorAddRemove menu(fixture);
    uint8_t target = 0;
    while (target < uint8_t(WidgetKind::Count) && menu.editorAddKind(target) != WidgetKind::Forecast) ++target;
    if (target == uint8_t(WidgetKind::Count)) std::_Exit(9);
    if (frame == 10)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Right));
    if (frame == 12) {
      // Select the real Settings -> Home widgets row before the retained Add flow.
      if (!activityManager.isCurrentActivityNamed("Home menu")) std::_Exit(9);
#if CROSSINK_APP_CAP_TOUCH
      if (mappedInputManager.hasTouch()) {
        const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
        const auto header = UITheme::getHeaderRect(renderer, UITheme::getInstance().getMetrics().headerHeight, safe);
        const int y = safe.y + booksync::DeviceMetrics::target(false) * 3 / 2 + 24;
        mappedInputManager.simulatorInjectTouchDown(safe.x + 50, y);
        mappedInputManager.simulatorInjectTouchRelease(safe.x + 50, y);
      } else
#endif
        mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    }
    if (frame == 14 || frame == 16)
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    if (frame >= 22 && frame < 22 + 2 * target && frame % 2 == 0) {
#if CROSSINK_APP_CAP_TOUCH
      if (mappedInputManager.hasTouch()) {
        mappedInputManager.simulatorInjectTouchDown(renderer.getScreenWidth() / 2, renderer.getScreenHeight() * 3 / 5);
        mappedInputManager.simulatorInjectTouchRelease(renderer.getScreenWidth() / 2,
                                                       renderer.getScreenHeight() * 2 / 5);
      } else
#endif
        mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    }
    if (frame == 18) mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
    if (frame > 60) {
      if (frame == 62) {
#if CROSSINK_APP_CAP_TOUCH
        if (mappedInputManager.hasTouch()) {
          const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
          const auto header = UITheme::getHeaderRect(renderer, UITheme::getInstance().getMetrics().headerHeight, safe);
          const int line = renderer.getLineHeight(UI_10_FONT_ID), height = line + 26;
          const int top = header.y + header.height + line * 3 + 28;
          const int capacity = (safe.y + safe.height - 48 - top) / height;
          const int x = safe.x + 50, y = top + (capacity - 1) * height + height / 2;
          mappedInputManager.simulatorInjectTouchDown(x, y);
          mappedInputManager.simulatorInjectTouchRelease(x, y);
        } else
#endif
          mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
      }
      if (frame < 66) return true;
      if (!fixture.selectedLast) std::_Exit(8);
      LOG_INF("BSW", "BookSync F40w goal/forecast PASS: twelve states, one batch, X3 off, Add last entry");
      std::fflush(nullptr);
    if (!fixture.page.textOnly)
      widgetActionReference(output, "specimen-role.pgm", "left",
                            BookSyncPresentation::Type::Value, 256, false);
    std::_Exit(0);
    }
  }
  if (frame < (scene == 11 && !fixture.page.textOnly ? 60u : 35u)) return true;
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
    const char* names[] = {"known",    "empty", "not-saved",  "off",         "unsupported", "stale",
                           "oversize", "error", "known-zero", "stale-empty", "wrong-book",  "add-list-final"};
    const auto path =
        std::filesystem::path(output) /
        (std::string(scene == 6 && fixture.secondaryOversize ? "oversize-secondary" : names[scene]) + ".pgm");
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) std::_Exit(4);
    std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
    std::fclose(file);
    if (!fixture.page.textOnly && scene == 5)
      captureTextReference(output, "age.reference", "Saved 2 days ago", BookSyncPresentation::sansFace(10).id, 256, false, EpdFontFamily::REGULAR, true);
  }
  if (scene == 11 && !fixture.page.textOnly) return true;
  frame = 0;
  if (scene == 6 && !fixture.secondaryOversize) {
    fixture.secondaryOversize = true;
    return true;
  }
  fixture.secondaryOversize = false;
  if (++scene == 12) {
    LOG_INF("BSW", "BookSync F40w goal/forecast PASS: twelve states, one batch, X3 off");
    std::fflush(nullptr);
    if (!fixture.page.textOnly)
      widgetActionReference(output, "specimen-role.pgm", "left",
                            BookSyncPresentation::Type::Value, 256, false);
    std::_Exit(0);
  }
  return true;
}
}  // namespace goalWidgetScenario
