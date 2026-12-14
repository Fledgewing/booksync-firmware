// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "CaptureTextReference.h"
#include "WidgetActionReference.h"
#include <Logging.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>

#include "activities/Activity.h"
#include "booksync/services/Layout.h"
#include "booksync/services/widgets/Light.h"
#include "booksync/services/widgets/QuickControls.h"
#include "booksync/system/Bootstrap.h"
#include "booksync/ui/WidgetHost.h"
#include "components/UITheme.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace deviceWidgetScenario {
using namespace booksync;
class Fixture final : public Library {
 public:
  HomePage page{};
  LibraryWindow publication{};
  DeviceWidgetBatch cards{};
  AccountView account{};
  unsigned batches = 0, commands = 0;
  mutable unsigned reads = 0, cardReads = 0;
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  HomePage homePage() const override { return page; }
  bool requestHomePage(uint8_t) override { return true; }
  Subscription subscribe() const override { return {publication.publication, 1, true}; }
  AccountView accountView() const override { return account; }
  CommandStatus deviceCommand(DeviceCommand command) override {
    if (command.revision != 7 || (command.action != DeviceAction::Night && command.action != DeviceAction::Wifi &&
                                  command.action != DeviceAction::LightLevel))
      std::_Exit(8);
    if (command.action == DeviceAction::LightLevel && command.value != 45) std::_Exit(10);
    ++commands;
    return CommandStatus::Accepted;
  }
  CommandStatus submit(Intent) override {
    ++commands;
    return CommandStatus::Unavailable;
  }
  void readWindow(LibraryWindow& out) const override {
    ++reads;
    out = publication;
  }
  void readDeviceWidgets(DeviceWidgetBatch& out) const override {
    ++cardReads;
    out = cards;
  }
  bool requestBatch(WindowBatchRequest batch) override {
    ++batches;
    ++publication.publication;
    publication.count = 0;
    publication.windowCount = batch.count;
    cards.requested = batch.deviceWidgets;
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
    page.count = page.textOnly ? 1 : 3;
    if (!page.textOnly) {
      page.widgets[0] = {WidgetKind::QuickControls, WindowSource::Unknown, 0, 0, 2, 1};
      page.widgets[1] = {WidgetKind::Light, WindowSource::Unknown, 0, 1, 1, 1};
    }
    page.widgets[page.count - 1] = {WidgetKind::Browse, WindowSource::OnDevice, 0, 2, 2, 1};
    static constexpr TimeCardState states[] = {
        TimeCardState::Ready,       TimeCardState::Empty, TimeCardState::NotSaved,    TimeCardState::Off,
        TimeCardState::Unsupported, TimeCardState::Ready, TimeCardState::Unavailable, TimeCardState::Ready};
    const TimeProjection options{states[sceneIndex], sceneIndex == 7 ? 2u : 0u, true, sceneIndex == 7};
    DeviceSnapshot native;
    native.revision = 7;
    native.controls.known = true;
    native.light = {40, true, true, true};
    account.available = account.signedIn = account.syncSupported = account.syncReady = true;
    account.ticket = {7, 9};
    if (sceneIndex == 1) {
      native.controls.known = false;
      native.light.known = false;
    }
    if (sceneIndex == 2) native = {};
    if (sceneIndex == 3) native.light.on = false;
    if (!mappedInputManager.hasTouch()) {
      native.revision = 7;
      // Main/stale prove real Classic hardware absence. Isolated empty/off
      // specimens exercise their published states independently of hardware.
      native.light.supported = sceneIndex == 1 || sceneIndex == 3;
    }
    projectQuickControls(native, {}, account, options, cards.controls);
    projectLightWidget(native, {}, options, cards.light);
    if (sceneIndex == 4) cards.light.hardwareAbsent = false;  // Explicit unsupported-copy specimen.
    if (sceneIndex == 1 && cards.light.status.state != TimeCardState::Empty) std::_Exit(10);
    if (sceneIndex == 3 && cards.light.status.state != TimeCardState::Off) std::_Exit(11);
    if (sceneIndex == 0 && !page.textOnly &&
        (cards.light.status.state !=
         (mappedInputManager.hasTouch() ? TimeCardState::Ready : TimeCardState::Unsupported)))
      std::_Exit(9);
    if (sceneIndex == 5) {
      ++cards.controls.status.bytes;
      ++cards.light.status.bytes;
    }
    batches = reads = cardReads = commands = 0;
  }
};
inline bool tick() {
  const char* output = std::getenv("BOOKSYNC_DEVICE_WIDGET_CAPTURES");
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
      mappedInputManager.simulatorInjectTouchDown(safe.x + 156, header.y + header.height + 58);
      mappedInputManager.simulatorInjectTouchRelease(safe.x + 156, header.y + header.height + 58);
    } else
#endif
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
#if CROSSINK_APP_CAP_TOUCH
  if (frame == 25 && scene == 0 && !fixture.page.textOnly && mappedInputManager.hasTouch()) {
    const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
    const auto header = UITheme::getHeaderRect(renderer, 64, safe);
    mappedInputManager.simulatorInjectTouchDown(safe.x + 190, header.y + header.height + 116 + 58);
    mappedInputManager.simulatorInjectTouchRelease(safe.x + 190, header.y + header.height + 116 + 58);
  }
#endif
  const bool lightFocus = !fixture.page.textOnly && !mappedInputManager.hasTouch();
  if (lightFocus) {
    const unsigned steps = scene == 0 || scene == 7 ? 4 : 1;
    for (unsigned n = 0; n < steps; ++n)
      if (frame == 42 + n * 2)
        mappedInputManager.simulatorInjectRelease(mappedInputManager.menuButton(MappedInputManager::Button::Down));
  }
  if (frame < 40 || (lightFocus && frame > 40 && frame < 56)) return true;
  if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(2);
  {
    RenderLock lock;
    if (fixture.batches != 1 || fixture.reads != 1 || fixture.cardReads != (fixture.page.textOnly ? 0u : 1u) ||
        fixture.commands != (scene == 0 && !fixture.page.textOnly ? (mappedInputManager.hasTouch() ? 2u : 1u) : 0u)) {
      LOG_ERR("BST", "Device widget paint/query isolation failed");
      std::_Exit(3);
    }
    std::filesystem::create_directories(output);
    static constexpr const char* names[] = {"known",       "empty",    "not-saved",   "off",
                                            "unsupported", "oversize", "unavailable", "stale"};
    const auto path = std::filesystem::path(output) / (std::string(fixture.page.textOnly ? "x3-off" : names[scene]) +
                                                       (lightFocus && frame >= 56 ? "-light-focused" : "") + ".pgm");
    FILE* image = std::fopen(path.c_str(), "wb");
    if (!image) std::_Exit(4);
    std::fprintf(image, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, image);
    std::fclose(image);
  }
  if (lightFocus && frame == 40) return true;
  frame = 0;
  if (++scene == 8 || fixture.page.textOnly) {
    LOG_INF("BST", "BookSync Light/Controls PASS: scenes=%u host=%u projection-alloc=0 paint-queries=0", scene,
            unsigned(sizeof(WidgetHost)));
    std::fflush(nullptr);
    if (!fixture.page.textOnly) {
      widgetActionReference(output, "specimen-role.pgm", "No frontlight", BookSyncPresentation::Type::Body, 284, true, false, BOOKSYNC_BODY_FONT_ID);
      captureTextReference(output, "off-copy.pgm", "Light off · 0%", BookSyncPresentation::sansFace(10).id, 256, false, EpdFontFamily::REGULAR, true);
      captureTextReference(output, "control-title.reference", "Wi-Fi", BookSyncPresentation::sansFace(13, false, true).id, 256, false, EpdFontFamily::BOLD);
      captureTextReference(output, "control-status.reference", "Off", BookSyncPresentation::sansFace(10).id, 256, false);
    }
    std::_Exit(0);
  }
  return true;
}
}  // namespace deviceWidgetScenario
