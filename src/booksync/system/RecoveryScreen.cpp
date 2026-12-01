// SPDX-License-Identifier: GPL-3.0-or-later
#include "RecoveryScreen.h"

#include <I18n.h>
#include <BitmapHelpers.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "StorageScreen.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/system/AccountScreen.h"
#include "booksync/system/Bootstrap.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
struct Copy {
  StrId cap, title, body, primary, secondary, label1, value1, label2, value2;
  uint8_t actions, rows;
};
static const Copy copy[] = {
    {StrId::STR_RECOVERY_CRASH_SUMMARY_CAP, StrId::STR_RECOVERY_CRASH_SUMMARY_TITLE,
     StrId::STR_RECOVERY_CRASH_SUMMARY_BODY, StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_0,
     StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_1, StrId::STR_RECOVERY_CRASH_SUMMARY_ROW_5,
     StrId::STR_RECOVERY_CRASH_SUMMARY_VALUE_5, StrId::STR_RECOVERY_CRASH_SUMMARY_ROW_7,
     StrId::STR_RECOVERY_CRASH_SUMMARY_VALUE_7, 2, 2},
    {StrId::STR_RECOVERY_CRASH_EMPTY_CAP, StrId::STR_RECOVERY_CRASH_EMPTY_TITLE, StrId::STR_RECOVERY_CRASH_EMPTY_BODY,
     StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_0, StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_0,
     StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_0, StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_0,
     StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_0, StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_0, 1, 0},
    {StrId::STR_RECOVERY_CRASH_SUMMARY_CAP, StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_1,
     StrId::STR_RECOVERY_DIAGNOSTICS_BODY, StrId::STR_RECOVERY_DIAGNOSTICS_ACTION_0,
     StrId::STR_RECOVERY_DIAGNOSTICS_ACTION_1, StrId::STR_RECOVERY_DIAGNOSTICS_ROW_5, StrId::STR_HOME_CONTROL_READY,
     StrId::STR_RECOVERY_DIAGNOSTICS_ROW_7, StrId::STR_RECOVERY_DIAGNOSTICS_VALUE_7, 2, 2},
    {StrId::STR_RECOVERY_EXPORT_CONFIRM_CAP, StrId::STR_RECOVERY_EXPORT_CONFIRM_TITLE,
     StrId::STR_RECOVERY_EXPORT_CONFIRM_BODY, StrId::STR_RECOVERY_EXPORT_CONFIRM_ACTION_0,
     StrId::STR_RECOVERY_EXPORT_CONFIRM_ACTION_1, StrId::STR_RECOVERY_EXPORT_CONFIRM_ACTION_0,
     StrId::STR_RECOVERY_EXPORT_CONFIRM_ACTION_0, StrId::STR_RECOVERY_EXPORT_CONFIRM_ACTION_0,
     StrId::STR_RECOVERY_EXPORT_CONFIRM_ACTION_0, 2, 0},
    {StrId::STR_RECOVERY_EXPORT_PROGRESS_CAP, StrId::STR_RECOVERY_EXPORT_PROGRESS_TITLE,
     StrId::STR_RECOVERY_EXPORT_PROGRESS_BODY, StrId::STR_RECOVERY_DIAGNOSTICS_ACTION_1,
     StrId::STR_RECOVERY_DIAGNOSTICS_ACTION_1, StrId::STR_RECOVERY_DIAGNOSTICS_ACTION_1,
     StrId::STR_RECOVERY_DIAGNOSTICS_ACTION_1, StrId::STR_RECOVERY_DIAGNOSTICS_ACTION_1,
     StrId::STR_RECOVERY_DIAGNOSTICS_ACTION_1, 1, 0},
    {StrId::STR_RECOVERY_CRASH_SUMMARY_CAP, StrId::STR_RECOVERY_EXPORT_DONE_TITLE, StrId::STR_RECOVERY_EXPORT_DONE_BODY,
     StrId::STR_RECOVERY_EXPORT_DONE_ACTION_0, StrId::STR_RECOVERY_EXPORT_DONE_ACTION_0,
     StrId::STR_RECOVERY_EXPORT_DONE_ACTION_0, StrId::STR_RECOVERY_EXPORT_DONE_ACTION_0,
     StrId::STR_RECOVERY_EXPORT_DONE_ACTION_0, StrId::STR_RECOVERY_EXPORT_DONE_ACTION_0, 1, 0},
    {StrId::STR_RECOVERY_EXPORT_FAILED_CAP, StrId::STR_RECOVERY_EXPORT_FAILED_TITLE,
     StrId::STR_RECOVERY_EXPORT_FAILED_BODY, StrId::STR_RECOVERY_EXPORT_FAILED_ACTION_0,
     StrId::STR_RECOVERY_EXPORT_FAILED_ACTION_1, StrId::STR_RECOVERY_EXPORT_FAILED_ACTION_0,
     StrId::STR_RECOVERY_EXPORT_FAILED_ACTION_0, StrId::STR_RECOVERY_EXPORT_FAILED_ACTION_0,
     StrId::STR_RECOVERY_EXPORT_FAILED_ACTION_0, 2, 0},
    {StrId::STR_RECOVERY_RECOVERY_START_CAP, StrId::STR_RECOVERY_RECOVERY_START_TITLE,
     StrId::STR_RECOVERY_RECOVERY_START_BODY, StrId::STR_RECOVERY_RECOVERY_START_ACTION_0,
     StrId::STR_RECOVERY_EXPORT_CONFIRM_ACTION_0, StrId::STR_RECOVERY_RECOVERY_START_ACTION_0,
     StrId::STR_RECOVERY_RECOVERY_START_ACTION_0, StrId::STR_RECOVERY_RECOVERY_START_ACTION_0,
     StrId::STR_RECOVERY_RECOVERY_START_ACTION_0, 2, 0},
    {StrId::STR_RECOVERY_EXPORT_CONFIRM_CAP, StrId::STR_RECOVERY_REPORT_CLEAR_TITLE,
     StrId::STR_RECOVERY_REPORT_CLEAR_BODY, StrId::STR_RECOVERY_REPORT_CLEAR_ACTION_0,
     StrId::STR_RECOVERY_REPORT_CLEAR_ACTION_1, StrId::STR_RECOVERY_REPORT_CLEAR_ACTION_0,
     StrId::STR_RECOVERY_REPORT_CLEAR_ACTION_0, StrId::STR_RECOVERY_REPORT_CLEAR_ACTION_0,
     StrId::STR_RECOVERY_REPORT_CLEAR_ACTION_0, 2, 0},
    {StrId::STR_RECOVERY_CRASH_SUMMARY_CAP, StrId::STR_RECOVERY_FIRST_RUN_TITLE, StrId::STR_RECOVERY_FIRST_RUN_BODY,
     StrId::STR_RECOVERY_FIRST_RUN_ACTION_0, StrId::STR_RECOVERY_FIRST_RUN_ACTION_1,
     StrId::STR_RECOVERY_FIRST_RUN_ACTION_0, StrId::STR_RECOVERY_FIRST_RUN_ACTION_0,
     StrId::STR_RECOVERY_FIRST_RUN_ACTION_0, StrId::STR_RECOVERY_FIRST_RUN_ACTION_0, 2, 0},
    {StrId::STR_RECOVERY_CRASH_SUMMARY_CAP, StrId::STR_RECOVERY_UPGRADE_NEWS_TITLE,
     StrId::STR_RECOVERY_UPGRADE_NEWS_BODY, StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_0,
     StrId::STR_RECOVERY_UPGRADE_NEWS_ACTION_1, StrId::STR_RECOVERY_UPGRADE_NEWS_ROW_5,
     StrId::STR_RECOVERY_DIAGNOSTICS_VALUE_7, StrId::STR_RECOVERY_UPGRADE_NEWS_ROW_7,
     StrId::STR_RECOVERY_UPGRADE_NEWS_VALUE_7, 2, 2},
    {StrId::STR_RECOVERY_RECOVERY_START_CAP, StrId::STR_RECOVERY_RECOVERY_ACTIVE_TITLE,
     StrId::STR_RECOVERY_RECOVERY_ACTIVE_BODY, StrId::STR_RECOVERY_RECOVERY_ACTIVE_ACTION_0,
     StrId::STR_RECOVERY_CRASH_SUMMARY_ACTION_1, StrId::STR_RECOVERY_RECOVERY_ACTIVE_ACTION_0,
     StrId::STR_RECOVERY_RECOVERY_ACTIVE_ACTION_0, StrId::STR_RECOVERY_RECOVERY_ACTIVE_ACTION_0,
     StrId::STR_RECOVERY_RECOVERY_ACTIVE_ACTION_0, 2, 0},
};
#ifdef SIMULATOR
Rect targets[3];
uint32_t paints = 0;
#endif
class RecoveryActivity final : public Activity {
  Library& library;
  const RecoveryScene initial;
  RecoveryView cached{};
  uint8_t focus = 0;
  kit::Frame frame() const { return kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  const Copy& text() const { return copy[static_cast<unsigned>(cached.scene)]; }
  kit::Flow flow() const {
    return kit::flow(renderer, frame(), I18N.get(text().title), I18N.get(text().body), text().rows);
  }
  int titleTop() const { return flow().titleY; }
  int bodyTop() const { return flow().bodyY; }
  int rowsTop() const { return flow().rowsY; }
  int actionTop() const { return flow().actionsY; }
  void paintActions(const kit::Frame& f) const {
    const auto controls = f.actions(actionTop(), text().actions);
    const auto& t = text();
    for (uint8_t i = 0; i < t.actions; ++i) {
      const auto b = controls.buttons[i];
      const int radius = f.textDevice ? 0 : b.height / 2;
      const bool filled = f.touch && i == 0;
      if (filled) renderer.fillRoundedRect(b.x, b.y, b.width, b.height, radius, Color::Black);
      renderer.drawRoundedRect(b.x, b.y, b.width, b.height, f.textDevice ? 1 : 2, radius, true);
      if (!f.touch && i == focus) {
        const int outset = f.unit(5);
        renderer.drawRoundedRect(b.x - outset, b.y - outset, b.width + 2 * outset, b.height + 2 * outset,
                                 f.textDevice ? 2 : 3, radius ? radius + outset : 0, true);
      }
      char label[128];
      std::snprintf(label, sizeof(label), "%s%s", f.textDevice && i == focus ? "› " : "",
                    I18N.get(i ? t.secondary : t.primary));
      kit::text(renderer, f, Rect{b.x + f.unit(12), b.y + 2, b.width - f.unit(24), b.height - 4}, label,
                kit::Type::Button, !f.textDevice, !filled);
    }
  }
  void paintRules() const {
    const auto f = frame();
    const auto pixel = grayPlanePixel(2, renderer.getRenderMode() == GfxRenderer::GRAYSCALE_MSB,
                                     renderer.grayPlanesAreAbsolute());
    if (!pixel.write) return;
    for (uint8_t i = 0; i < text().rows; ++i) {
      const auto r = f.row(rowsTop() + i * f.unit(62));
      renderer.drawLine(r.x, r.y + r.height - 1, r.x + r.width - 1, r.y + r.height - 1, pixel.black);
    }
  }
  void dispatch(RecoveryAction action) {
    const auto previous = cached.scene;
    if (previous == RecoveryScene::ExportFailed && action == RecoveryAction::Secondary) {
      // Keep the live owner, report, failure and Try again focus underneath the
      // read-only child. Pop restores this exact view without retiring it.
      if (showStorage(renderer, mappedInput, library)) focus = 0;
      return;
    }
    if (library.recoveryAction({cached.owner, cached.revision, action}) != CommandStatus::Accepted) return;
    // Navigation is deferred until the service's durable checkpoint confirms retirement.
    destination = action == RecoveryAction::Secondary ? previous : RecoveryScene::Empty;
  }
  RecoveryScene destination = RecoveryScene::Empty;
  void leave() {
    if (destination == RecoveryScene::FirstRun) {
      destination = RecoveryScene::Empty;
      showServiceChoice(renderer, mappedInput, library);
    } else if (destination == RecoveryScene::News) {
      showUpgradeReview(renderer, mappedInput);
    } else if (cached.basic)
      activityManager.goHome();
    else
      activityManager.popActivity();
  }

 public:
  RecoveryActivity(GfxRenderer& renderer, MappedInputManager& input, Library& library, RecoveryScene scene)
      : Activity("Recovery", renderer, input), library(library), initial(scene) {}
  void onEnter() override {
    Activity::onEnter();
    cached = library.openRecovery(initial);
    if (!cached.live) {
      LOG_ERR("BSR", "Recovery view unavailable");
      finish();
      return;
    }
    requestUpdate();
  }
  void onExit() override {
    library.retireRecovery(cached.owner);
#ifdef SIMULATOR
    for (auto& target : targets) target = Rect{};
#endif
    Activity::onExit();
  }
  bool blocksGlobalInput() const override { return true; }
  void loop() override {
    const auto next = library.recoveryView();
    if (next.owner != cached.owner || !next.live) {
      {
        RenderLock lock;
        cached.live = false;
      }
      leave();
      return;
    }
    if (next.revision != cached.revision) {
      {
        RenderLock lock;
        cached = next;
        focus = 0;
      }
      // In particular, expose Saving before the next serialized export step.
      if (requestUpdateAndWait() != RequestUpdateResult::Rendered) requestUpdate();
      return;
    }
    RenderLock lock;
    int x = 0, y = 0;
    const bool tapped = mappedInput.wasScreenTapped(x, y);
    const auto f = frame();
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        (tapped && x >= f.back().x && x < f.back().x + f.back().width && y >= f.back().y &&
         y < f.back().y + f.back().height)) {
      dispatch(RecoveryAction::Back);
      return;
    }
    if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down)) ||
        mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      focus = (focus + 1) % text().actions;
      requestUpdate();
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm))
      dispatch(focus ? RecoveryAction::Secondary : RecoveryAction::Primary);
    else if (tapped) {
      const auto controls = f.actions(actionTop(), text().actions);
      const int index = TouchActionButtons::indexAt(controls, x, y);
      if (index >= 0) dispatch(index ? RecoveryAction::Secondary : RecoveryAction::Primary);
    }
  }
  void paintFrame() {
    renderer.clearScreen();
    const auto f = frame();
    const auto c = f.content();
    const auto& t = text();
    kit::header(renderer, f, tr(STR_RECOVERY_CONTEXT));
    kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)}, I18N.get(t.cap));
    kit::paragraph(renderer, f, Rect{c.x, titleTop(), c.width, f.unit(110)}, I18N.get(t.title), kit::Type::Title);
    kit::paragraph(renderer, f, Rect{c.x, bodyTop(), c.width, f.unit(160)}, I18N.get(t.body));
    if (t.rows) {
      const bool limited = f.textDevice && cached.limited && cached.scene == RecoveryScene::Summary;
      char numbered[96];
      const char* label = I18N.get(t.label1);
      if (f.textDevice) {
        std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), 1, label);
        label = numbered;
      }
      kit::row(renderer, f, f.row(rowsTop()), label, I18N.get(limited ? StrId::STR_RECOVERY_LIMITED : t.value1));
      label = I18N.get(limited ? StrId::STR_RECOVERY_FULL_REPORT : t.label2);
      if (f.textDevice) {
        std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), 2, label);
        label = numbered;
      }
      kit::row(renderer, f, f.row(rowsTop() + f.unit(62)), label,
               I18N.get(limited ? StrId::STR_RECOVERY_UNAVAILABLE : t.value2));
    }
    paintActions(f);
    kit::footer(renderer, f, I18N.get(t.title), f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT));
#ifdef SIMULATOR
    ++paints;
    for (uint8_t i = 0; i < 2; ++i) targets[i] = i < t.actions ? f.actions(actionTop(), t.actions).buttons[i] : Rect{};
    targets[2] = f.back();
#endif
  }
  void render(RenderLock&&) override {
    if (!cached.live) return;
    renderer.setRenderMode(GfxRenderer::BW);
    paintFrame();
    if (!text().rows || !renderer.supportsTextGrayscale()) {
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      return;
    }
    // Two horizontal rules replay through the existing gray planes. No new
    // framebuffer, scratch allocation or retained row payload is needed.
    renderer.displayGrayscaleBase(HalDisplay::HALF_REFRESH);
    for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
      renderer.clearScreen(0x00);
      renderer.setRenderMode(mode);
      paintRules();
      if (mode == GfxRenderer::GRAYSCALE_LSB) renderer.copyGrayscaleLsbBuffers();
      else renderer.copyGrayscaleMsbBuffers();
    }
    renderer.displayGrayBuffer();
    renderer.setRenderMode(GfxRenderer::BW);
    paintFrame();
    renderer.cleanupGrayscaleWithFrameBuffer();
  }
};
static_assert(sizeof(RecoveryActivity) <= 512);
}  // namespace
void showRecovery(GfxRenderer& renderer, MappedInputManager& input, Library& library, RecoveryScene scene) {
  if (activityManager.isReaderActivity() || activityManager.requiresExclusiveStorageLoop()) return;
  // ActivityManager owns <=512 bytes for this foreground screen. Its lifetime spans
  // loops; stack storage cannot outlive this navigation call. No payload/task/FB.
  auto screen = makeUniqueNoThrow<RecoveryActivity>(renderer, input, library, scene);
  if (!screen) {
    LOG_ERR("BSR", "Cannot allocate recovery screen");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
#ifdef SIMULATOR
bool recoveryControlCenter(uint8_t index, int& x, int& y) {
  RenderLock lock;
  if (index >= 3 || targets[index].width <= 0) return false;
  const auto r = targets[index];
  x = r.x + r.width / 2;
  y = r.y + r.height / 2;
  return true;
}
uint32_t recoveryPaints() {
  RenderLock lock;
  return paints;
}
#endif
}  // namespace booksync
