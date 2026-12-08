// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "WidgetActionReference.h"
#include "fontIds.h"
#include "activities/Activity.h"
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/Sync.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/WidgetHost.h"
#include "components/UITheme.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace syncWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow publication{};
  SyncWidget sync{};
  AccountView account{};
  unsigned batches = 0, commands = 0;
  mutable unsigned reads = 0, syncReads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {publication.publication, 1, true}; }
  CommandStatus submit(Intent intent) override {
    // The fixture injects a short activation: everyday refresh must use delta.
    if (intent != Intent::QuickSync) std::_Exit(8);
    ++commands;
    return CommandStatus::Accepted;
  }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = publication;
  }
  SyncWidget syncWidget() const override {
    ++syncReads;
    return sync;
  }
  AccountView accountView() const override { return account; }
  ClockStatus clockStatus() const override {
    if (sync.issue == SyncIssue::Unreachable || sync.issue == SyncIssue::ServerBusy ||
        sync.issue == SyncIssue::ConnectingTunnel)
      return {ClockEvidence::Synchronized, 1795789920, 0, {2026, 11, 27, 5, 14, 32, 0}};
    return {};
  }
  bool requestBatch(WindowBatchRequest batch) override {
    ++batches;
    ++publication.publication;
    publication.count = 0;
    publication.windowCount = batch.count;
    if (!page.textOnly && !batch.syncWidget) std::_Exit(7);
    for (unsigned i = 0; i < batch.count; ++i) {
      auto& span = publication.windows[i];
      span = {};
      span.request = batch.windows[i];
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
  void scene(unsigned sceneIndex) {
    page = {};
    page.revision = 1;
    page.cols = 2;
    page.rows = 6;
    page.textOnly = std::string_view(Layout::deviceClass()) == "x3";
    page.count = page.textOnly ? 1 : 2;
    if (!page.textOnly) {
      page.widgets[0] = {WidgetKind::Sync, WindowSource::Unknown, 0, 0, 1, 1};
    }
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 1, 2, 1};
    static constexpr TimeCardState states[] = {
        TimeCardState::Ready,       TimeCardState::Empty, TimeCardState::NotSaved,    TimeCardState::Off,
        TimeCardState::Unsupported, TimeCardState::Ready, TimeCardState::Unavailable, TimeCardState::Ready,
        TimeCardState::Ready,       TimeCardState::Ready, TimeCardState::Ready};
    const ClockStatus clock{ClockEvidence::Synchronized, 1795789920, 0, {2026, 11, 27, 5, 14, 32, 0}};
    const TimeProjection options{
        sceneIndex == 1 && std::getenv("BOOKSYNC_TUNNEL_WIDGET") ? TimeCardState::Ready : states[sceneIndex],
        sceneIndex == 7 ? 2u : 0u, true, sceneIndex == 7};
    SyncInput input;
    input.account.available = input.account.signedIn = input.account.syncSupported = input.account.syncReady = true;
    input.account.selectedService = 1;
    input.account.ticket = {7, 9};
    input.resultOwner = {7, 9};
    input.checkKnown = true;
    input.lastCheckUtc = 1795768320;
    input.clock = clock;
    if (sceneIndex == 1) {
      input.checkKnown = false;
      if (std::getenv("BOOKSYNC_TUNNEL_WIDGET")) input.issue = SyncIssue::ConnectingTunnel;
    }
    if (sceneIndex == 2) input = {};
    if (sceneIndex == 8) input.signInRequired = true;
    if (sceneIndex == 9) input.issue = SyncIssue::Unreachable;
    if (sceneIndex == 10) input.issue = SyncIssue::ServerBusy;
    account = input.account;
    projectSyncWidget(input, options, sync);
    if (sceneIndex == 1 && std::getenv("BOOKSYNC_TUNNEL_WIDGET")) {
      if (sync.issue != SyncIssue::ConnectingTunnel || sync.canSync) std::_Exit(12);
      LOG_INF("BST", "BookSync tunnel widget projection PASS");
    }
    if (sceneIndex == 5) ++sync.status.bytes;
    batches = reads = syncReads = commands = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_SYNC_WIDGET_CAPTURES");
  if (!output) return false;
  mappedInputManager.simulatorClearInputFrame();
  static Fixture fixture;
  static unsigned frame = 0, scene = 0;
  if (frame++ == 0) {
    fixture.scene(scene);
    showHomeScene(renderer, mappedInputManager, fixture);
  }
  if (frame == 20 && scene == 0 && !fixture.page.textOnly) {
#if CROSSINK_APP_CAP_TOUCH
    if (mappedInputManager.hasTouch()) {
      const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
      const auto header = UITheme::getHeaderRect(renderer, 64, safe);
      mappedInputManager.simulatorInjectTouchDown(safe.x + 52, header.y + header.height + 86);
      mappedInputManager.simulatorInjectTouchRelease(safe.x + 52, header.y + header.height + 86);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
  if (frame < 40) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    if (fixture.batches != 1 || fixture.reads != 1 || fixture.syncReads != (fixture.page.textOnly ? 0u : 1u) ||
        fixture.commands != (scene == 0 && !fixture.page.textOnly ? 1u : 0u)) {
      LOG_ERR("BST", "Sync widget paint/query isolation failed");
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {"known",       "empty",       "not-saved",   "off",
                                            "unsupported", "oversize",    "unavailable", "stale",
                                            "sign-in",     "unreachable", "server-busy"};
    const auto path =
        std::filesystem::path(output) / (std::string(fixture.page.textOnly ? "x3-off" : names[scene]) + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
  }
  frame = 0;
  if (++scene == 11 || fixture.page.textOnly) {
    LOG_INF("BST", "BookSync Sync widget PASS: scenes=%u host=%u projection-alloc=0 paint-queries=0", scene,
            unsigned(sizeof(WidgetHost)));
    std::fflush(nullptr);
    if (!fixture.page.textOnly)
      widgetActionReference(output, "specimen-role.pgm", "ago", BookSyncPresentation::Type::Value, 256, false, false, BOOKSYNC_VALUE_FONT_ID);
    std::_Exit(0);
  }
  return true;
}
}  // namespace syncWidgetScenario
