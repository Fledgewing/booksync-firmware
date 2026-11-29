// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#ifdef SIMULATOR
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/services/Layout.h"
#include "booksync/system/Bootstrap.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace compactViewportScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow value{};
  unsigned batches = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { std::_Exit(8); }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {value.publication, 1, true}; }
  void readWindow(LibraryWindow& out) const override { out = value; }
  bool requestBatch(WindowBatchRequest request) override {
    ++batches;
    ++value.publication;
    value.windowCount = request.count;
    for (unsigned i = 0; i < request.count; ++i) {
      auto& span = value.windows[i];
      span.request = request.windows[i];
      span.availability = Availability::Ready;
      span.bytes = sizeof(WindowSpan);
    }
    return true;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_COMPACT_VIEWPORT_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixtures[2];
  static unsigned frame = 0, scene = 0;
  auto& fixture = fixtures[scene];
  if (frame++ == 0) {
    fixture.page.revision = 1;
    fixture.page.rows = scene ? 7 : 6;
    fixture.page.cols = 2;
    fixture.page.textOnly = std::string_view(Layout::deviceClass()) == "x3";
    fixture.page.count = fixture.page.textOnly ? 1 : 4;
    fixture.page.widgets[0] = {
        WidgetKind::Browse, WindowSource::Unknown, 0, 0, uint8_t(fixture.page.textOnly ? 2 : 1), 1};
    fixture.page.widgets[1] = {WidgetKind::Browse, WindowSource::Unknown, 1, 0, 1, 1};
    fixture.page.widgets[2] = {WidgetKind::Shelf, WindowSource::Recent, 0, 1, 2, 2};
    fixture.page.widgets[3] = {WidgetKind::Browse, WindowSource::Unknown, 0, 3, 2, 1};
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame < 35) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered || fixture.batches != 1) std::_Exit(2);
  {
    RenderLock lock;
    std::filesystem::create_directories(output);
    const auto path = std::filesystem::path(output) / (fixture.page.textOnly ? "x3-retained.pgm"
                                                       : scene               ? "custom.pgm"
                                                                             : "main.pgm");
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) std::_Exit(3);
    std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
    std::fclose(file);
  }
  if (fixture.page.textOnly || ++scene == 2) {
    LOG_INF("BSW", "BookSync compact viewport PASS: one batch, main/custom grids, X3 retained");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  frame = 0;
  return true;
}
}  // namespace compactViewportScenario
#endif
