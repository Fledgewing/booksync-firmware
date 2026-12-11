// SPDX-License-Identifier: GPL-3.0-or-later
#include "UpdateScreen.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>

#include "RecoveryScreen.h"
#include "StorageScreen.h"
#include "UpdateCopy.h"
#include "UpdateRuntime.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "booksync/services/OfflineLibrary.h"
#include "booksync/ui/updates/Panel.h"
#include "components/BookSyncPresentation.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
#ifdef SIMULATOR
class UpdateActivity;
UpdateActivity* liveActivity = nullptr;
int progressSample = -1;
Rect targets[5];
uint8_t liveFocus = 0;
bool liveMenu = false, liveDetails = false;
#endif
class UpdateActivity final : public Activity {
  Library& library;
  UpdatesPanel panel;
  uint8_t focus = 0;
  bool details = false;
  // Translation formatting belongs to this one fallible activity allocation,
  // never a payload-sized local temporary or a second framebuffer.
  char body[192]{}, rowLabel[96]{}, percent[16]{};
  TouchActionButtons::Layout buttons;
  int titleY = 0, bodyY = 0, rowsY = 0, actionsY = 0;
  // CSS .number line box (30px * 1.3), then .progress margin and height.
  static constexpr int progressBarOffset = 39 + 24;
  static constexpr int progressBarHeight = 12;
  void drawProgressValue(const kit::Frame& f, Rect box) const {
    // Mockup .number: 30px sans, Bold 700, in a 39px line box. Reuse the
    // registered 25px bold sans face; scale glyphs directly without a buffer.
    const int font = kit::font(kit::Type::Title, true);
    const auto style = EpdFontFamily::BOLD;
    const int scale = f.unit(30) * 256 / 25;
    const auto ink = renderer.getScaledTextInkBounds(font, percent, style, scale);
    const int baseline = box.y + (box.height - (ink.bottom - ink.top)) / 2 - ink.top;
    int x = box.x;
    renderer.beginTextClip(box.x, box.y, box.width, box.height);
    const auto* cursor = reinterpret_cast<const uint8_t*>(percent);
    while (const auto cp = utf8NextCodepoint(&cursor))
      x += renderer.drawScaledCodepoint(font, cp, style, x, baseline, scale);
    renderer.endTextClip();
  }
  kit::Frame frame() const { return kit::settingsFrame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  const char* heading() const {
    return details              ? tr(STR_C3_UP_DETAILS_TITLE)
           : panel.updateMenu() ? tr(STR_C3_UP_MENU_TITLE)
                                : I18N.get(updateCopy(panel.memo().screen).title);
  }
  void composeUpdate() {
    const auto f = frame();
    const auto c = f.content();
    body[0] = 0;
    if (!panel.updateMenu()) {
      const auto& copy = updateCopy(panel.memo().screen);
      if (copy.formatted)
        std::snprintf(body, sizeof(body), I18N.get(copy.body),
                      panel.memo().screen == UpdateScreen::Success ? panel.memo().installed : panel.memo().available);
      else
        std::snprintf(body, sizeof(body), "%s", I18N.get(copy.body));
    }
    const auto layout = kit::flow(renderer, f, heading(), body);
    titleY = layout.titleY;
    bodyY = layout.bodyY;
    rowsY = layout.rowsY;
    const bool rows = panel.updateMenu() || details || panel.memo().screen == UpdateScreen::Ready;
    actionsY = rowsY + (rows ? (panel.updateMenu() && f.area.height < f.area.width ? f.unit(98) : f.unit(146)) : 0);
    if (!details && !panel.updateMenu() && panel.memo().screen == UpdateScreen::Download)
      actionsY = rowsY + f.unit(progressBarOffset + progressBarHeight + 22);
    buttons = f.actions(actionsY, details ? 1 : panel.updateChoices(), f.area.height >= f.area.width);
    if (panel.updateMenu()) {
      buttons.count = panel.updateChoices();
      for (unsigned i = 0; i < buttons.count; ++i)
        buttons.buttons[i] = f.row(actionsY + i * f.unit(f.area.height < f.area.width ? 40 : 54),
                                   f.area.height < f.area.width ? 40 : 54);
    }
  }
  const char* menuLabel(unsigned i) const {
    return I18N.get(i == 0   ? StrId::STR_C3_UP_CHECK_NOW
                    : i == 1 ? StrId::STR_C3_UP_PREVIOUS
                    : i == 2 ? StrId::STR_C3_UP_WHATS_NEW
                             : StrId::STR_C3_UP_INSTALL_SAVED);
  }
  void paintRow(unsigned i, StrId label, const char* value) {
    const auto f = frame();
    if (f.textDevice)
      std::snprintf(rowLabel, sizeof(rowLabel), tr(STR_REMINDER_NUMBERED_FORMAT), i + 1, I18N.get(label));
    else
      std::snprintf(rowLabel, sizeof(rowLabel), "%s", I18N.get(label));
    const int height = panel.updateMenu() && f.area.height < f.area.width ? 40 : 62;
    kit::row(renderer, f, f.row(rowsY + i * f.unit(height), height), rowLabel, value, false);
  }
  UpdateRoute chooseUpdate(unsigned i) {
    if (details) {
      details = false;
      requestUpdate();
      return UpdateRoute::None;
    }
    return panel.activateUpdate(i);
  }
  void navigateUpdate(UpdateRoute destination) {
    if (destination == UpdateRoute::Close)
      finish();
    else if (destination == UpdateRoute::Home || destination == UpdateRoute::Book)
      activityManager.goHome();
    else if (destination == UpdateRoute::Details) {
      details = true;
      focus = 0;
      requestUpdate();
    } else if (destination == UpdateRoute::StoragePage || destination == UpdateRoute::News) {
      auto child = destination == UpdateRoute::StoragePage
                       ? createStorageScreen(renderer, mappedInput, library)
                       : createRecoveryScreen(renderer, mappedInput, library, RecoveryScene::News);
      if (!child) {
        requestUpdate();
        return;
      }
      {
        RenderLock lock;
        prepareUpdateChild();
        endUpdates();
      }
      // Push retains the parent's Activity object. Explicitly retire the large
      // session, then use the manager's normal result callback on return.
      startActivityForResult(std::move(child), [this](const ActivityResult&) {
        RenderLock lock;
        if (!beginUpdates()) LOG_ERR("UPDATE", "Cannot resume update session after child");
        panel.enterUpdates();
        focus = 0;
        details = false;
      });
    }
  }

 public:
  UpdateActivity(GfxRenderer& renderer, MappedInputManager& input, Library& library)
      : Activity("BookSyncUpdates", renderer, input), library(library), panel(library) {}
  void onEnter() override {
    Activity::onEnter();
#ifdef SIMULATOR
    liveActivity = this;
#endif
    if (!beginUpdates()) LOG_ERR("UPDATE", "Update screen opened without an admitted session");
    panel.enterUpdates();
    focus = std::min<unsigned>(focus, panel.updateChoices() ? panel.updateChoices() - 1 : 0);
    requestUpdate();
  }
  void onExit() override {
    endUpdates();
#ifdef SIMULATOR
    liveActivity = nullptr;
    for (auto& target : targets) target = Rect{};
    liveMenu = liveDetails = false;
#endif
    Activity::onExit();
  }
  bool blocksGlobalInput() const override { return true; }
  bool preventAutoSleep() override { return !panel.memo().canLeave; }
  bool allowGlobalHomeGesture() const override { return panel.memo().canLeave; }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  void loop() override {
    const auto inputScreen = panel.memo().screen;
    const bool inputMenu = panel.updateMenu();
    workUpdates(activityManager.isCurrentActivity(this));
    UpdateRoute destination = UpdateRoute::None;
    {
      RenderLock lock;
      if (panel.pollUpdates()) {
        focus = 0;
        details = false;
        requestUpdate();
        // Input was sampled for the prior screen. A synchronous writer/result
        // transition must not reinterpret its Back/Confirm on the new screen.
        if (inputMenu != panel.updateMenu() || (!inputMenu && inputScreen != panel.memo().screen)) return;
      }
      composeUpdate();
      const unsigned count = details ? 1 : panel.updateChoices();
      int x = 0, y = 0;
      const bool tapped = mappedInput.wasScreenTapped(x, y);
      const auto back = frame().back();
      const bool backPressed =
          mappedInput.wasReleased(MappedInputManager::Button::Back) ||
          (tapped && x >= back.x && x < back.x + back.width && y >= back.y && y < back.y + back.height);
      if (backPressed) {
        if (details) {
          details = false;
          requestUpdate();
        } else
          destination = panel.backUpdate();
      } else if (count) {
        if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
          focus = (focus + 1) % count;
          requestUpdate();
        } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
          focus = (focus + count - 1) % count;
          requestUpdate();
        } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
          destination = chooseUpdate(focus);
          requestUpdate();
        } else if (tapped) {
          const int index = TouchActionButtons::indexAt(buttons, x, y);
          if (index >= 0) {
            focus = index;
            destination = chooseUpdate(focus);
            requestUpdate();
          }
        }
      }
    }
    navigateUpdate(destination);
  }
  void render(RenderLock&&) override {
    if (!renderer.hasFrameBuffer()) return;
    unsigned progress = panel.memo().percent;
#ifdef SIMULATOR
    const bool sample = progressSample >= 0;
    if (sample) progress = progressSample;
    progressSample = -1;
#endif
    renderer.clearScreen();
    composeUpdate();
    const auto f = frame();
    const auto c = f.content();
    const bool paused = !panel.updateMenu() && !panel.memo().canLeave;
    kit::header(renderer, f, panel.updateMenu() ? tr(STR_C3_UP_MENU_TITLE) : tr(STR_C3_UP_SUBTITLE), nullptr, false,
                paused ? tr(STR_C4_WAIT_HEADER) : nullptr);
    const auto& copy = updateCopy(panel.memo().screen);
    if (!panel.updateMenu())
      kit::text(renderer, f, Rect(c.x, c.y, c.width, f.unit(20)), I18N.get(copy.cap), kit::Type::Section);
    kit::paragraph(renderer, f, Rect(c.x, titleY, c.width, f.footer().y - titleY), heading(), kit::Type::Title);
    if (body[0]) kit::paragraph(renderer, f, Rect(c.x, bodyY, c.width, f.footer().y - bodyY), body);
    if (panel.updateMenu() || details || panel.memo().screen == UpdateScreen::Ready) {
      paintRow(0, StrId::STR_INSTALLED, panel.memo().installed);
      paintRow(1, panel.updateMenu() ? StrId::STR_C3_UP_CHANNEL : StrId::STR_C3_UP_AVAILABLE_LABEL,
               panel.updateMenu() ? tr(STR_C3_UP_PREVIEW) : panel.memo().available);
    }
    if (!details && !panel.updateMenu() &&
        (panel.memo().screen == UpdateScreen::Download || panel.memo().screen == UpdateScreen::Install ||
         panel.memo().screen == UpdateScreen::RollbackProgress)) {
      std::snprintf(percent, sizeof(percent), tr(STR_C3_UP_PERCENT_FORMAT), progress);
      drawProgressValue(f, Rect(c.x, rowsY, c.width, f.unit(39)));
      const int y = rowsY + f.unit(progressBarOffset), h = f.unit(progressBarHeight);
      renderer.drawRect(c.x, y, c.width, h, true);
      // The filled portion meets the outline, as in CSS; no white inset halo.
      renderer.fillRect(c.x, y, c.width * int(progress) / 100, h, true);
    }
    if (panel.updateMenu()) {
      for (unsigned i = 0; i < buttons.count; ++i) {
        if (f.textDevice)
          std::snprintf(rowLabel, sizeof(rowLabel), tr(STR_REMINDER_NUMBERED_FORMAT), i + 3, menuLabel(i));
        else
          std::snprintf(rowLabel, sizeof(rowLabel), "%s", menuLabel(i));
        kit::row(renderer, f, buttons.buttons[i], rowLabel, "", !f.touch && i == focus, true);
      }
    } else {
      const char* labels[2] = {details ? tr(STR_BACK) : I18N.get(copy.actions[0]), I18N.get(copy.actions[1])};
      kit::drawActions(renderer, f, buttons, labels, details ? -1 : copy.primary, focus);
    }
    kit::footer(renderer, f, "",
                paused    ? tr(STR_C4_PAUSED)
                : f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT)
                          : tr(STR_C3_UP_BUTTON_HINT));
#ifdef SIMULATOR
    for (auto& target : targets) target = Rect{};
    for (unsigned i = 0; i < buttons.count; ++i) targets[i] = buttons.buttons[i];
    targets[4] = f.back();
    liveFocus = focus;
    liveMenu = panel.updateMenu();
    liveDetails = details;
#endif
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    // Private native owner only: public Library/UI cannot forge this proof.
#ifdef SIMULATOR
    if (!sample)
#endif
      acknowledgeUpdateFrame(panel.memo().revision);
  }
#ifdef SIMULATOR
  // Render-only evidence on a real, already visible progress screen. Never
  // changes Library values, commands, revisions or the service paint proof.
  bool captureProgressSample(const char* path, uint8_t progress) {
    RenderLock lock;
    if (progress > 100 ||
        (panel.memo().screen != UpdateScreen::Install && panel.memo().screen != UpdateScreen::RollbackProgress))
      return false;
    progressSample = progress;
    render(std::move(lock));
    FILE* out = std::fopen(path, "wb");
    if (!out) {
      LOG_ERR("C3UI", "Cannot open progress sample");
      return false;
    }
    const auto f = frame();
    const auto c = f.content();
    std::fprintf(out, "P5\n# render-only percent %u bar %d %d %d %d\n%d %d\n255\n", unsigned(progress), c.x,
                 rowsY + f.unit(progressBarOffset), c.width, f.unit(progressBarHeight), renderer.getScreenWidth(),
                 renderer.getScreenHeight());
    for (int y = 0; y < renderer.getScreenHeight(); ++y)
      for (int x = 0; x < renderer.getScreenWidth(); ++x) std::fputc(renderer.isPixelBlack(x, y) ? 0 : 255, out);
    const bool writeFailed = std::ferror(out) != 0;
    const bool closeFailed = std::fclose(out) != 0;
    if (writeFailed || closeFailed) {
      LOG_ERR("C3UI", "Cannot write progress sample");
      return false;
    }
    return true;
  }
#endif
};
static_assert(sizeof(UpdateActivity) <= 1024);
}  // namespace
bool showUpdates(GfxRenderer& renderer, MappedInputManager& input) {
  auto screen = makeUniqueNoThrow<UpdateActivity>(renderer, input, offlineLibrary());
  if (!screen) {
    LOG_ERR("UPDATE", "Cannot allocate bounded update screen");
    return false;
  }
  activityManager.pushActivity(std::move(screen));
  return true;
}
#ifdef SIMULATOR
bool captureUpdateProgressSample(const char* path, uint8_t progress) {
  return liveActivity && liveActivity->captureProgressSample(path, progress);
}
bool updateControlCenter(uint8_t index, int& x, int& y) {
  RenderLock lock;
  if (index >= 5 || targets[index].width <= 0) return false;
  x = targets[index].x + targets[index].width / 2;
  y = targets[index].y + targets[index].height / 2;
  return true;
}
uint8_t updateFocusedChoice() {
  RenderLock lock;
  return liveFocus;
}
bool updateMenuVisible() {
  RenderLock lock;
  return liveMenu;
}
bool updateDetailsVisible() {
  RenderLock lock;
  return liveDetails;
}
#endif
}  // namespace booksync
