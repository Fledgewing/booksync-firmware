// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <Memory.h>
#if CROSSINK_SCALABLE_FONTS
#include <ScalableBuiltins.h>
#endif

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "booksync/system/FinishRecoveryScreen.h"
#include "fontIds.h"
extern GfxRenderer renderer;
extern MappedInputManager mappedInputManager;
namespace finishRecoveryScenario {
using namespace booksync;
namespace kit = BookSyncPresentation;
struct Fixture final : Library {
  Capabilities capabilities() const override { return {}; }
  Snapshot snapshot() const override { return {}; }
  CommandStatus submit(Intent) override { return CommandStatus::Unavailable; }
  FinishRecoveryView view{};
  mutable unsigned reads = 0;
  unsigned undo = 0, home = 0, back = 0;
  uint32_t nativePosition = 360;
  bool refuse = false;
  FinishRecoveryView finishRecoveryView() const override {
    ++reads;
    return view;
  }
  bool finishRecoveryAction(FinishRecoveryRequest request) override {
    const auto a = request.action;
    if (refuse) return false;
    if (a == FinishRecoveryAction::Undo && (request.lifetime != view.lifetime || request.event != view.event))
      return false;
    if (a == FinishRecoveryAction::Undo) {
      ++undo;
      view.state = FinishRecoveryState::UndoPending;
    }
    if (a == FinishRecoveryAction::Home) ++home;
    if (a == FinishRecoveryAction::BackToBook) ++back;
    return true;
  }
};
// Invented book content from the gallery is fixture data, never shipped reader
// content. The actual recovery Activity draws only the sheet over this parent.
class Page final : public Activity {
  // Native-only fixture: wrap once at entry using the same measured font that
  // draws the page. Reuse these lines during paint; no per-frame heap churn.
  std::array<std::vector<std::string>, 3> paragraphs_;

 public:
  Page() : Activity("F20FixturePage", ::renderer, ::mappedInputManager) {}
  void onEnter() override {
#if CROSSINK_SCALABLE_FONTS
    ensureScalableBuiltinFamily(renderer, 1);
#endif
    const auto f = kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3());
    const int id = f.textDevice ? UI_10_FONT_ID : BITTER_10_FONT_ID;
    static const char* const paragraphs[] = {
        "The ferry had gone, but the harbour was still bright. Beyond the glass, the little lamps along the pier began "
        "to glow.",
        "We left the atlas open at the final page. For once, there was nowhere else we needed to be.",
        "In the quiet room, the last light stayed with us."};
    for (unsigned i = 0; i < paragraphs_.size(); ++i)
      paragraphs_[i] = renderer.wrappedText(id, paragraphs[i], f.area.width - 2 * f.unit(25), 8);
    requestUpdate();
  }
  void render(RenderLock&&) override {
    const auto f = kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3());
    renderer.clearScreen();
    kit::text(renderer, f, Rect{f.area.x + f.unit(16), f.area.y, f.unit(56), f.unit(54)}, "‹ Back", kit::Type::Value);
    const auto titleBox = Rect{f.area.x + f.unit(84), f.area.y, f.area.width - f.unit(96), f.unit(54)};
    const auto ink = renderer.getTextVerticalBounds(UI_12_FONT_ID, "Glasswater", EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, titleBox.x, titleBox.y + (titleBox.height - ink.bottom + ink.top) / 2 - ink.top,
                      "Glasswater", true, EpdFontFamily::BOLD);
    renderer.drawLine(f.area.x, f.area.y + f.unit(54), f.area.x + f.area.width - 1, f.area.y + f.unit(54));
    const int id = f.textDevice ? UI_10_FONT_ID : BITTER_10_FONT_ID;
    renderer.drawCenteredText(f.textDevice ? UI_12_FONT_ID : BITTER_12_FONT_ID, f.area.y + f.unit(78),
                              "The last light");
    const int left = f.area.x + f.unit(25), width = f.area.width - 2 * f.unit(25);
    const int top = f.area.y + f.unit(126);
    const int bottom = f.area.y + f.area.height - f.unit(48);
    renderer.beginTextClip(left, top, width, bottom - top);
    int y = top;
    for (const auto& paragraph : paragraphs_) {
      for (const auto& line : paragraph) {
        if (renderer.getTextWidth(id, line.c_str()) > width) std::_Exit(63);
        renderer.drawText(id, left, y, line.c_str());
        y += f.unit(30);
      }
      y += f.unit(15);
    }
    renderer.endTextClip();
    const int foot = f.area.y + f.area.height - f.unit(48);
    renderer.fillRect(f.area.x, foot, f.area.width, f.unit(48), false);
    renderer.drawLine(f.area.x, foot, f.area.x + f.area.width - 1, foot);
    kit::text(renderer, f, Rect{f.area.x + f.unit(16), foot, f.area.width / 2, f.unit(48)},
              f.touch ? "Reading" : "Back · Select", kit::Type::Value);
    kit::text(renderer, f, Rect{f.area.x + f.area.width - f.unit(160), foot, f.unit(144), f.unit(48)},
              "360 / 360 · 100%", kit::Type::Value, true);
  }
};
inline uint64_t pixels() {
  uint64_t hash = 1469598103934665603ULL;
  for (int y = 0; y < renderer.getScreenHeight(); ++y)
    for (int x = 0; x < renderer.getScreenWidth(); ++x) hash = (hash ^ renderer.isPixelBlack(x, y)) * 1099511628211ULL;
  return hash;
}
inline void capture(const char* out, const char* name) {
  std::filesystem::create_directories(out);
  const auto path = std::filesystem::path(out) / (std::string(name) + ".pgm");
  FILE* file = std::fopen(path.c_str(), "wb");
  if (!file) std::_Exit(51);
  std::fprintf(file, "P5\n%d %d\n255\n", renderer.getScreenWidth(), renderer.getScreenHeight());
  for (int y = 0; y < renderer.getScreenHeight(); ++y)
    for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, file);
  std::fclose(file);
}
inline bool tick() {
  const char* out = std::getenv("BOOKSYNC_FINISH_RECOVERY_CAPTURES");
  if (!out) return false;
  static Fixture fixture;
  static unsigned frame = 0;
  static uint64_t before = 0;
  static Activity* parent = nullptr;
  const auto n = frame++;
  const unsigned state = unsigned(std::atoi(std::getenv("BOOKSYNC_FINISH_RECOVERY_STATE")));
  const char* mode = std::getenv("BOOKSYNC_FINISH_RECOVERY_ACTION");
  mappedInputManager.simulatorClearInputFrame();
  if (n == 0) {
    fixture.view.available = true;
    fixture.view.lifetime = 17;
    fixture.view.event = 23;
    fixture.view.state = static_cast<FinishRecoveryState>(state);
    std::strcpy(fixture.view.title.data(), "Glasswater");
    fixture.refuse = !std::strcmp(mode, "refused");
    activityManager.replaceActivity(makeUniqueNoThrow<Page>());
  }
  if (n == 8) {
    if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(52);
    RenderLock lock;
    parent = activityManager.simulatorCurrentActivity();
    before = pixels();
    // Validate unclipped parent-page margins before the overlay can hide any
    // offending text. This catches font/profile-specific backdrop overflow.
    const auto f = kit::frame(renderer, mappedInputManager.hasTouch(), gpio.deviceIsX3());
    const int left = f.area.x + f.unit(25), right = f.area.x + f.area.width - f.unit(25);
    for (int y = f.area.y + f.unit(126); y < f.area.y + f.area.height - f.unit(48); ++y) {
      for (int x = f.area.x; x < left; ++x)
        if (renderer.isPixelBlack(x, y)) std::_Exit(64);
      for (int x = right; x < f.area.x + f.area.width; ++x)
        if (renderer.isPixelBlack(x, y)) std::_Exit(65);
    }
    capture(out, "before-missing-reader");
  }
  if (n == 10) activityManager.pushActivity(createFinishRecovery(renderer, mappedInputManager, fixture));
  if (n == 22) {
    const auto reads = fixture.reads;
    if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(53);
    RenderLock lock;
    if (reads != fixture.reads || fixture.undo || fixture.home || fixture.back) std::_Exit(54);
    capture(out, "after");
  }
  const bool stale = !std::strcmp(mode, "stale");
  const bool wantUndo = !std::strcmp(mode, "undo") || stale, wantHome = !std::strcmp(mode, "home");
  if (n == 26 && stale) ++fixture.view.lifetime;
  if (n == 26 && !mappedInputManager.hasTouch() && (wantUndo || wantHome))
    mappedInputManager.simulatorInjectRelease(
        mappedInputManager.menuButton(wantHome ? MappedInputManager::Button::Down : MappedInputManager::Button::Up));
  if (n == 30) {
    const bool physicalBack = !std::strcmp(mode, "back") || !std::strcmp(mode, "refused");
    if (physicalBack)
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
    else if (mappedInputManager.hasTouch()) {
      const auto f = kit::frame(renderer, true, gpio.deviceIsX3());
      const auto b = finishRecoveryControl(f, wantUndo   ? FinishRecoveryAction::Undo
                                              : wantHome ? FinishRecoveryAction::Home
                                                         : FinishRecoveryAction::BackToBook);
      const int x = !std::strcmp(mode, "outside") ? f.area.x + f.unit(100) : b.x + b.width / 2;
      const int y = !std::strcmp(mode, "outside") ? f.area.y + f.unit(140) : b.y + b.height / 2;
#if CROSSINK_APP_CAP_TOUCH
      mappedInputManager.simulatorInjectTouchDown(x, y);
      mappedInputManager.simulatorInjectTouchRelease(x, y);
#endif
    } else
      mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Confirm);
  }
  if (n == 38 && wantUndo && state == 0 && !stale) {
    if (fixture.undo != 1 || fixture.view.state != FinishRecoveryState::UndoPending) std::_Exit(55);
    if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(56);
    RenderLock lock;
    capture(out, "undo-accepted");
  }
  if (n == 38 && fixture.refuse) {
    if (activityManager.simulatorCurrentActivity() == parent || fixture.undo || fixture.back || fixture.home)
      std::_Exit(61);
  }
  if (n == 40 && (wantUndo || fixture.refuse)) {
    fixture.refuse = false;
    mappedInputManager.simulatorInjectRelease(MappedInputManager::Button::Back);
  }
  if (n == 55) {
    if (fixture.nativePosition != 360 || fixture.undo != unsigned(wantUndo && state == 0 && !stale) ||
        fixture.home != unsigned(wantHome) || fixture.back != unsigned(!wantHome))
      std::_Exit(57);
    if (wantHome) {
      if (!activityManager.simulatorCurrentActivity() || !activityManager.simulatorCurrentActivity()->isHomeActivity())
        std::_Exit(62);
    } else if (activityManager.simulatorCurrentActivity() != parent)
      std::_Exit(58);
    if (activityManager.requestUpdateAndWait() != RequestUpdateResult::Rendered) std::_Exit(59);
    RenderLock lock;
    if (!wantHome && pixels() != before) std::_Exit(60);
    std::puts("BookSync F20 recovery PASS: cached paint, exact parent return, scoped action");
    std::fflush(nullptr);
    std::_Exit(0);
  }
  return true;
}
}  // namespace finishRecoveryScenario
