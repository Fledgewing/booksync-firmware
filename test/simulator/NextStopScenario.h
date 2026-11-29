// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/NextStop.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/WidgetHost.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace nextStopScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow publication{};
  NextStopWidget route{};
  unsigned batches = 0, commands = 0;
  mutable unsigned reads = 0, routeReads = 0;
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
  void readNextStopWidget(NextStopWidget& out) const override {
    ++routeReads;
    out = route;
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
    page = {};
    page.revision = 1;
    page.cols = 2;
    page.rows = index == 9 ? 7 : 6;
    page.textOnly = std::strcmp(Layout::deviceClass(), "x3") == 0;
    page.count = page.textOnly ? 1 : 2;
    page.pages = 1;
    if (!page.textOnly) page.widgets[0] = {WidgetKind::NextStop, WindowSource::Unknown, 0, 0, 2, 1};
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    reader::ChapterValue captured;
    captured.open = 7;
    captured.revision = index + 1;
    captured.format = 1;
    captured.state = reader::ChapterState::Ready;
    captured.chapter = 2;
    captured.remaining = 4;
    captured.toNextSeconds = 720;
    captured.toEndSeconds = 7200;
    captured.toNextKnown = captured.toEndKnown = index != 1;
    std::snprintf(captured.book.data(), captured.book.size(), "Synthetic current book");
    std::snprintf(captured.current.data(), captured.current.size(), "River paths");
    std::snprintf(captured.next.data(), captured.next.size(), "Across the water");
    RouteProjection options;
    if (index == 2) captured.state = reader::ChapterState::NoContents;
    if (index == 3) captured.state = reader::ChapterState::NotSaved;
    if (index == 4) options.enabled = false;
    if (index == 5) captured.state = reader::ChapterState::Unsupported;
    if (index == 7) captured.state = reader::ChapterState::Unavailable;
    options.stale = options.ageKnown = index == 8;
    options.ageDays = 2;
    projectNextStopWidget(captured, options, route);
    if (index == 6 || index == 9) ++route.bytes;
    batches = reads = routeReads = commands = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_NEXT_STOP_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0, scene = 0;
  if (frame++ == 0) {
    fixture.scene(scene);
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame == 20 && (scene == 6 || scene == 9) && !fixture.page.textOnly) {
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
    const unsigned expected = !fixture.page.textOnly && scene == 6 ? 2 : 1;
    if (fixture.batches != expected || fixture.reads != expected ||
        fixture.routeReads != (fixture.page.textOnly ? 0 : expected) || fixture.commands) {
      LOG_ERR("BSN", "Next stop publication/input isolation failed: %u/%u/%u", fixture.batches, fixture.reads,
              fixture.routeReads);
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {"known",       "pace-unknown", "empty",       "not-saved", "off",
                                            "unsupported", "oversize",     "unavailable", "stale",     "small"};
    const auto path =
        std::filesystem::path(output) / (std::string(fixture.page.textOnly ? "x3-off" : names[scene]) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
  }
  if (fixture.page.textOnly || ++scene == 10) {
    LOG_INF("BSN", "BookSync Next stop PASS: scenes=%u paint-io=0", fixture.page.textOnly ? 1 : 10);
    std::fflush(nullptr);
    std::_Exit(0);
  }
  frame = 0;
  return true;
}
}  // namespace nextStopScenario
