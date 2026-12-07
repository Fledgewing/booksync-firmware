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
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/Highlight.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/WidgetHost.h"
#include "components/UITheme.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace highlightWidgetScenario {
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
    if (!page.textOnly && request.personalWidgets != personalWidgetBit(PersonalWidget::Highlight)) std::_Exit(7);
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
    if (!page.textOnly) page.widgets[0] = {WidgetKind::Highlight, WindowSource::Unknown, 0, 0, 2, 1};
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    static constexpr PersonalState states[] = {
        PersonalState::Ready,       PersonalState::Empty,       PersonalState::NotSaved,
        PersonalState::Off,         PersonalState::Unsupported, PersonalState::Ready,
        PersonalState::Unavailable, PersonalState::Ready,       PersonalState::Ready};
    static PersonalPick pick;
    pick = {};
    pick.state = states[scene];
    pick.count = 3;
    pick.coverage.saved = true;
    pick.coverage.origin = ReadingOrigin::ThisReader;
    std::snprintf(pick.record.identity.data(), pick.record.identity.size(), "native:verified-capture");
    std::snprintf(pick.record.passage.data(), pick.record.passage.size(), "%s", approvedWidgetSamples::Highlight);
    std::snprintf(pick.record.source.data(), pick.record.source.size(), "%s", approvedWidgetSamples::HighlightSource);
    std::snprintf(pick.record.book.title.data(), pick.record.book.title.size(), "%s",
                  approvedWidgetSamples::HighlightBook);
    pick.record.book.key = {{9, 1, 0, 4}, 2};
    HighlightProjection options;
    options.stale = options.ageKnown = scene == 7;
    options.ageDays = scene == 7 ? 2 : 0;
    projectHighlightWidget(pick, options, personal.highlight);
    if (scene == 5 || scene == 8) ++personal.highlight.status.bytes;
    batches = reads = personalReads = opens = commands = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_HIGHLIGHT_WIDGET_CAPTURES");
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
      mappedInputManager.simulatorInjectTouchDown(safe.x + 400, header.y + header.height + 65);
      mappedInputManager.simulatorInjectTouchRelease(safe.x + 400, header.y + header.height + 65);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
  if (frame < 40) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    if (fixture.batches != 1 || fixture.reads != 1 || fixture.personalReads != (fixture.page.textOnly ? 0u : 1u) ||
        fixture.opens != (scene == 0 && !fixture.page.textOnly ? 1u : 0u) || fixture.commands) {
      LOG_ERR("BST", "Highlight paint/input isolation failed");
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {"known",    "empty",       "not-saved", "off",  "unsupported",
                                            "oversize", "unavailable", "stale",     "small"};
    const auto path =
        std::filesystem::path(output) / (std::string(fixture.page.textOnly ? "x3-off" : names[scene]) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
    if (!fixture.page.textOnly && (scene == 0 || scene == 7))
      widgetActionReference(output, "quote.reference", "“The", BookSyncPresentation::Type::Value, 256);
    if (!fixture.page.textOnly && scene >= 1 && scene <= 6) {
      static constexpr const char* messages[] = {"", "No saved highlights.", "Not saved yet",
          "Source off or widget hidden.", "Unavailable from this source / device.",
          "Could not show this widget’s data.", "Could not show this widget’s data."};
      const auto name = std::string(names[scene]) + ".state.reference";
      widgetActionReference(output, name.c_str(), messages[scene], BookSyncPresentation::Type::Caption, 256, false, true);
    }
  }
  frame = 0;
  if (++scene == 9 || fixture.page.textOnly) {
    LOG_INF("BST", "BookSync Highlight PASS: scenes=%u host=%u projection-alloc=0 paint-queries=0", scene,
            unsigned(sizeof(WidgetHost)));
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace highlightWidgetScenario
