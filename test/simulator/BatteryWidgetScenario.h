// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CaptureTextReference.h"
#include "components/BookSyncPresentation.h"
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/interface/BatteryWidget.h"
#include "booksync/services/Layout.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/WidgetHost.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace batteryWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow publication{};
  BatteryWidgetValue battery{};
  unsigned batches = 0, commands = 0;
  mutable unsigned reads = 0, batteryReads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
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
  void readBatteryWidget(BatteryWidgetValue& out) const override {
    ++batteryReads;
    out = battery;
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
    const unsigned state = index % 10;
    const bool large = index >= 10;
    page = {};
    page.revision = 1;
    page.cols = 2;
    page.rows = state == 9 ? 7 : 6;
    page.textOnly = std::strcmp(Layout::deviceClass(), "x3") == 0;
    page.count = page.textOnly ? 1 : 2;
    page.pages = 1;
    if (!page.textOnly)
      page.widgets[0] = {WidgetKind::Battery,    WindowSource::Unknown, 0, 0,
                         uint8_t(large ? 2 : 1), uint8_t(large ? 2 : 1)};
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, uint8_t(large ? 2 : 1), 2, 1};
    battery.clear();
    battery.state = StatsCardState::Ready;
    battery.percentageKnown = true;
    battery.percentage = state == 1 ? 0 : 72;
    battery.usualSeconds = {194400, true};
    battery.readingRemaining = {63000, true};
    battery.standbyRemaining = {432000, true};
    battery.readingRate = {410, true};
    battery.standbyRate = {60, true};
    battery.weekUsed = {7600, true};
    battery.lastChargeAge = {494520, true};
    if (state == 1) {
      battery.usualSeconds = {0, true};
      battery.readingRemaining = {0, true};
      battery.standbyRemaining = {0, true};
    }
    battery.lastChargeLocalKnown = true;
    battery.lastChargeWeekday = 0;
    battery.lastChargeHour = 21;
    battery.lastChargeMinute = 10;
    if (state == 2) {
      battery.clear();
      battery.state = StatsCardState::Empty;
    }
    if (state == 3) battery.state = StatsCardState::NotSaved;
    if (state == 4) battery.state = StatsCardState::Off;
    if (state == 5) battery.state = StatsCardState::Unsupported;
    if (state == 7) battery.state = StatsCardState::Unavailable;
    if (state == 8) {
      battery.stale = battery.ageKnown = true;
      battery.ageDays = 2;
    }
    if (state == 6 || state == 9) ++battery.bytes;
    batches = reads = batteryReads = commands = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_BATTERY_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0, scene = 0;
  if (frame++ == 0) {
    fixture.scene(scene);
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame == 20 && (scene % 10 == 6 || scene % 10 == 9) && !fixture.page.textOnly) {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      mappedInputManager.simulatorInjectTouchDown(scene >= 10 ? 414 : 180, scene >= 10 ? 260 : 155);
      mappedInputManager.simulatorInjectTouchRelease(scene >= 10 ? 414 : 180, scene >= 10 ? 260 : 155);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
  if (frame < 40) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    const unsigned expected = !fixture.page.textOnly && scene % 10 == 6 ? 2 : 1;
    if (fixture.batches != expected || fixture.reads != expected ||
        fixture.batteryReads != (fixture.page.textOnly ? 0 : expected) || fixture.commands) {
      LOG_ERR("BSN", "Battery publication/input isolation failed: %u/%u/%u", fixture.batches, fixture.reads,
              fixture.batteryReads);
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {"known",       "zero",     "empty",       "not-saved", "off",
                                            "unsupported", "oversize", "unavailable", "stale",     "small"};
    const auto path = std::filesystem::path(output) /
                      (std::string(fixture.page.textOnly ? "x3-off" : (scene >= 10 ? "large-" : "main-")) +
                       (fixture.page.textOnly ? "" : names[scene % 10]) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
    if (!fixture.page.textOnly && scene == 8)
      captureTextReference(output, "age.reference", "Saved 2 days ago", BookSyncPresentation::sansFace(10).id, 256, false, EpdFontFamily::REGULAR, true);
  }
  if (fixture.page.textOnly || ++scene == 20) {
    LOG_INF("BSN", "BookSync Battery PASS: scenes=%u paint-io=0", fixture.page.textOnly ? 1 : 20);
    std::fflush(nullptr);
    std::_Exit(0);
  }
  frame = 0;
  return true;
}
}  // namespace batteryWidgetScenario
