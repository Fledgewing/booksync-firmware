// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/services/Layout.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/WidgetHost.h"
#include "booksync/ui/widgets/Sync.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace widgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow published{};
  unsigned batches = 0;
  mutable unsigned reads = 0;
  unsigned scene = 0;
  uint32_t opened = 0, secondShelfBook = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  SyncWidget syncWidget() const override {
    // The starter fixture can be composed with a Home preset containing Sync.
    // A known scene needs saved sync evidence, rather than Library's default.
    SyncWidget value;
    if (scene == 0) {
      value.status.state = TimeCardState::Ready;
      value.issue = SyncIssue::NoIssue;
      value.ageKnown = value.canSync = true;
      value.ageSeconds = 6 * 60 * 60;
      value.scope = {7, 9};
    }
    return value;
  }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {published.publication, 1, true}; }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = published;
  }
  CommandStatus open(BookKey key) override {
    opened = key.ordinal;
    return CommandStatus::Accepted;
  }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  bool requestBatch(WindowBatchRequest batch) override {
    ++batches;
    ++published.publication;
    published.count = 0;
    published.windowCount = batch.count;
    for (unsigned i = 0; i < batch.count; ++i) {
      auto& span = published.windows[i];
      span = {};
      span.request = batch.windows[i];
      span.first = published.count;
      span.availability = scene == 3 ? Availability::NotSaved : Availability::Ready;
      span.bytes = sizeof(WindowSpan);
      span.total = scene == 1 ? 0 : 7;
      if (scene != 1 && scene != 3) {
        span.count = batch.windows[i].limit;
        span.bytes += span.count * sizeof(BookRow);
        for (uint16_t n = 0; n < span.count; ++n) {
          auto& row = published.rows[published.count++];
          std::snprintf(row.title.data(), row.title.size(), "Synthetic book %u", published.count);
          row.key.ordinal = published.count;
          row.readingKnown = true;
          row.page = 42;
          row.pages = 100;
        }
      }
      if (scene == 0 && span.count >= 2) {
        for (uint8_t slot = 0; slot < page.count; ++slot)
          if (page.widgets[slot].kind == WidgetKind::Shelf && page.widgets[slot].source == span.request.source)
            secondShelfBook = published.rows[span.first + 1].key.ordinal;
      }
      if (scene == 2 && i == 0) span.availability = Availability::Unavailable;
      if (scene == 2 && i == 1) span.bytes = 16385;
    }
    return true;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_WIDGET_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  // The device Home is the widget grid wherever the grid is compiled in; only
  // the X3 (C3) shows the native card stack.
  const bool nativeLayout = std::getenv("BOOKSYNC_WIDGET_NATIVE") != nullptr;
  const bool cardHome = BOOKSYNC_WIDGET_C3 && nativeLayout;
  static Fixture fixture;
  static unsigned frame = 0, scene = 0;
  if (frame++ == 0) {
    static Layout layout;
    if (!layout.project(Layout::defaults(), Layout::deviceClass(), 0, fixture.page)) std::_Exit(1);
    fixture.scene = scene;
    const auto sync = fixture.syncWidget();
    if (scene == 0 && (sync.status.state != TimeCardState::Ready || sync.issue != SyncIssue::NoIssue ||
                       !sync.ageKnown || !sync.canSync || sync.ageSeconds != 21600))
      std::_Exit(6);
    if (scene != 0 && sync.ageKnown) std::_Exit(7);
#if BOOKSYNC_WIDGET_SYNC
    if (scene == 0 && !fixture.page.textOnly) {
      widgets::SyncDrawing drawing;
      if (widgets::Sync::syncState(sync) != TimeCardState::Ready ||
          !widgets::Sync::layoutSync(sync, WidgetBox{224, 108, 15, false}, drawing) || drawing.count != 4 ||
          drawing.marks[1].line != widgets::SyncLine::Age || drawing.marks[2].line != widgets::SyncLine::Check ||
          drawing.marks[3].line != widgets::SyncLine::Action || drawing.action.height != 50)
        std::_Exit(8);
    }
#endif
    fixture.batches = fixture.reads = 0;
    showHomeScene(renderer, mappedInputManager, fixture, false,
                  nativeLayout ? HomeSceneLayout::Device : HomeSceneLayout::WidgetGrid);
  }
  // Grid specimens include the Book list's All action. The native device
  // list starts on its first book, so its second book takes one fewer move.
  // X3 starts on a shelf too: grid includes All, native starts on book one.
  if (scene == 0) {
    if (fixture.page.textOnly ? (frame == 15 || (!cardHome && frame == 18))
                              : (frame >= 15 && frame <= (cardHome ? 30u : 33u) && (frame - 15) % 3 == 0))
      mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
    if (frame == (fixture.page.textOnly ? 23u : 36u))
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
  // Keep the specimen at Sync now (four moves from Continue), before the
  // independent second-book navigation assertion moves into Also reading.
  const bool knownCapture = scene == 0 && !fixture.page.textOnly && frame == 26;
  if (frame < 40 && !knownCapture) return true;
  if (scene == 0 && !knownCapture && (!fixture.secondShelfBook || fixture.opened != fixture.secondShelfBook)) {
    LOG_ERR("BSW", "Shelf focus selected %u instead of second book %u", unsigned(fixture.opened),
            unsigned(fixture.secondShelfBook));
    std::_Exit(5);
  }
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    if (fixture.batches != 1 || fixture.reads != 1) {
      LOG_ERR("BSW", "Home did repeated batch work: %u/%u", fixture.batches, fixture.reads);
      std::_Exit(3);
    }
    // Keep the original final batch/read checkpoint after navigation too.
    if (scene != 0 || fixture.page.textOnly || knownCapture) {
      std::filesystem::create_directories(output);
      const char* names[] = {"known", "empty", "independent-errors", "not-saved"};
      const auto file = std::filesystem::path(output) / (std::string(names[scene]) + ".pgm");
      FILE* image = std::fopen(file.c_str(), "wb");
      if (!image) std::_Exit(4);
      std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
      for (int y = 0; y < renderer.getScreenHeight(); ++y)
        for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
      std::fclose(image);
    }
  }
  if (knownCapture) return true;
  frame = 0;
  if (++scene == 4) {
    LOG_INF("BSW", "BookSync F34 PASS: four offline starter scenes, one batch/read, no paint queries; host=%u",
            unsigned(sizeof(WidgetHost)));
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace widgetScenario
