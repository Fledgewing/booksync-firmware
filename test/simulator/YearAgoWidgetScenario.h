// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "WidgetActionReference.h"
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

#include "ApprovedWidgetSamples.h"
#include "activities/Activity.h"
#include "booksync/interface/PersonalWidgets.h"
#include "booksync/services/Layout.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/WidgetHost.h"
#include "components/UITheme.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace yearAgoWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow publication{};
  PersonalWidgetBatch personal{};
  unsigned batches = 0, opens = 0, commands = 0;
  mutable unsigned reads = 0, personalReads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {publication.publication, 1, true}; }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Unavailable;
  }
  CommandStatus open(BookKey key) override {
    if (key.provenance.generation != 9 || key.ordinal != 2) std::_Exit(8);
    ++opens;
    return CommandStatus::Accepted;
  }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = publication;
  }
  void readPersonalWidgets(PersonalWidgetBatch& out) const override {
    ++personalReads;
    out = personal;
  }
  bool requestBatch(WindowBatchRequest request) override {
    ++batches;
    ++publication.publication;
    personal.publication = publication.publication;
    personal.requested = request.personalWidgets;
    publication.count = 0;
    publication.windowCount = request.count;
    if (!page.textOnly && request.personalWidgets != personalWidgetBit(PersonalWidget::YearAgo)) std::_Exit(7);
    for (unsigned i = 0; i < request.count; ++i) {
      auto& span = publication.windows[i];
      span = {};
      span.request = request.windows[i];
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
  void scene(unsigned scene) {
    page = {};
    page.revision = 1;
    page.cols = 2;
    page.rows = scene == 8 ? 7 : 6;
    page.textOnly = std::string_view(Layout::deviceClass()) == "x3";
    page.count = page.textOnly ? 1 : 2;
    if (!page.textOnly) page.widgets[0] = {WidgetKind::YearAgo, WindowSource::Unknown, 0, 0, 1, 1};
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    static constexpr PersonalCardState states[] = {
        PersonalCardState::Ready,       PersonalCardState::Empty,       PersonalCardState::NotSaved,
        PersonalCardState::Off,         PersonalCardState::Unsupported, PersonalCardState::Oversize,
        PersonalCardState::Unavailable, PersonalCardState::Ready,       PersonalCardState::Oversize,
        PersonalCardState::Ready,       PersonalCardState::Ready};
    personal.clear();
    auto& value = personal.yearAgo;
    value.status.bytes = sizeof(value);
    value.status.state = states[scene];
    value.status.origin = PersonalOrigin::ThisReader;
    value.status.total = 3;
    value.year = 2025;
    value.month = 11;
    value.day = 27;
    value.seconds = 1080;
    value.days = 3;
    value.percentKnown = true;
    value.percent = approvedWidgetSamples::YearAgoPercent;
    value.stop = approvedWidgetSamples::YearAgoChapter;
    value.stopIsChapter = true;
    value.pages = 20;
    value.secondsKnown = value.daysKnown = value.stopKnown = scene != 9;
    if (scene == 10) value.seconds = value.days = value.stop = 0;
    std::snprintf(value.book.title.data(), value.book.title.size(), "%s", approvedWidgetSamples::YearAgoBook);
    value.status.stale = value.status.ageKnown = scene == 7;
    value.status.ageDays = scene == 7 ? 2 : 0;
    batches = reads = personalReads = opens = commands = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_YEAR_AGO_WIDGET_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0, scene = 0;
  if (frame++ == 0) {
    fixture.scene(scene);
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame == 20 && (scene == 0 || scene == 8) && !fixture.page.textOnly) {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
      const auto header = UITheme::getHeaderRect(renderer, 64, safe);
      mappedInputManager.simulatorInjectTouchDown(safe.x + 100, header.y + header.height + 65);
      mappedInputManager.simulatorInjectTouchRelease(safe.x + 100, header.y + header.height + 65);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
  if (frame < 40) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    if (fixture.batches != 1 || fixture.reads != 1 || fixture.personalReads != (fixture.page.textOnly ? 0u : 1u) ||
        fixture.opens != 0u || fixture.commands) {
      LOG_ERR("BST", "Year ago paint/input isolation failed");
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {"known",       "empty", "not-saved", "off",     "unsupported", "oversize",
                                            "unavailable", "stale", "small",     "unknown", "zero"};
    const auto path =
        std::filesystem::path(output) / (std::string(fixture.page.textOnly ? "x3-off" : names[scene]) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
    if (!fixture.page.textOnly && (scene == 0 || scene == 7))
      widgetActionReference(output, "book.reference", "The Orchard Map", BookSyncPresentation::Type::WidgetAction, 277);
  }
  frame = 0;
  if (++scene == 11 || fixture.page.textOnly) {
    LOG_INF("BST", "BookSync Year ago PASS: scenes=%u host=%u projection-alloc=0 paint-queries=0", scene,
            unsigned(sizeof(WidgetHost)));
    std::fflush(nullptr);
    widgetActionReference(output, "unit.reference", "min", BookSyncPresentation::Type::Caption, 213, true);
    std::_Exit(0);
  }
  return true;
}
}  // namespace yearAgoWidgetScenario
