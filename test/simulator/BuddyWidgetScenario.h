// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CaptureTextReference.h"
#include "WidgetActionReference.h"
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/Buddy.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/WidgetHost.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace buddyWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow publication{};
  BuddyWidget buddy{};
  unsigned batches = 0, commands = 0;
  mutable unsigned reads = 0, buddyReads = 0;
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
  void readBuddyWidget(BuddyWidget& out) const override {
    ++buddyReads;
    out = buddy;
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
    if (!page.textOnly) page.widgets[0] = {WidgetKind::Buddy, WindowSource::Unknown, 0, 0, 1, 1};
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    buddy.clear();
    buddy.state = StatsCardState::Ready;
    buddy.seconds = index == 1 ? 1 : 1440;
    buddy.timeKnown = true;
    if (index == 2) { buddy.state = StatsCardState::Empty; buddy.seconds = 0; }
    if (index == 3) buddy.state = StatsCardState::NotSaved;
    if (index == 4) buddy.state = StatsCardState::Off;
    if (index == 5) buddy.state = StatsCardState::Unsupported;
    if (index == 7) buddy.state = StatsCardState::Unavailable;
    if (index == 8) { buddy.stale = buddy.ageKnown = true; buddy.ageDays = 2; }
    if (index == 6 || index == 9) ++buddy.bytes;
    batches = reads = buddyReads = commands = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_BUDDY_CAPTURES");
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
      mappedInputManager.simulatorInjectTouchDown(180, 155);
      mappedInputManager.simulatorInjectTouchRelease(180, 155);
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
        fixture.buddyReads != (fixture.page.textOnly ? 0 : expected) || fixture.commands) {
      LOG_ERR("BSN", "Buddy publication/input isolation failed: %u/%u/%u", fixture.batches, fixture.reads,
              fixture.buddyReads);
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {"known",       "subminute", "empty",       "not-saved", "off",
                                            "unsupported", "oversize",     "unavailable", "stale",     "small"};
    const auto path =
        std::filesystem::path(output) / (std::string(fixture.page.textOnly ? "x3-off" : names[scene]) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
    if (!fixture.page.textOnly && (scene == 0 || scene == 8))
      captureTextReference(output, "metadata.reference", "24 min today · On this reader", BookSyncPresentation::sansFace(10).id, 256, false, EpdFontFamily::REGULAR, true);
  }
  if (fixture.page.textOnly || ++scene == 10) {
    LOG_INF("BSN", "BookSync Reading buddy PASS: scenes=%u paint-io=0", fixture.page.textOnly ? 1 : 10);
    std::fflush(nullptr);
    if (!fixture.page.textOnly)
      widgetActionReference(output, "specimen-role.pgm", "A little, every day.",
                            BookSyncPresentation::Type::Button, 224, false, false, BOOKSYNC_LABEL_FONT_ID);
    std::_Exit(0);
  }
  frame = 0;
  return true;
}
}  // namespace buddyWidgetScenario
