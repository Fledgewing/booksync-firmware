// SPDX-License-Identifier: GPL-3.0-or-later
#include "SettingsControlScreen.h"

#include <AppCapabilities.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>

#include <cstdio>

#include "Bootstrap.h"
#include "CardControlScreen.h"
#include "FontAssetsScreen.h"
#include "NetworkPhase.h"
#include "SettingsControlRuntime.h"
#include "SettingsSecurityScreen.h"
#include "UpdateScreen.h"
#include "activities/Activity.h"
#include "activities/settings/ClockSyncActivity.h"
#include "booksync/ui/settings/DeviceControls.h"
#include "components/BookSyncPresentation.h"
#include "components/UITheme.h"
namespace booksync {
namespace {
namespace kit = BookSyncPresentation;
using Scene = ControlScene;
struct Copy {
  StrId title, body;
};
static constexpr Copy copy[] = {{StrId::STR_C4_HUB_TITLE, StrId::STR_C4_HUB_BODY},
                                {StrId::STR_C4_DISPLAY_TITLE, StrId::STR_C4_DISPLAY_BODY},
                                {StrId::STR_C4_CALIBRATION_TITLE, StrId::STR_C4_CALIBRATION_BODY},
                                {StrId::STR_C4_CALIBRATION_EDIT_TITLE, StrId::STR_C4_CALIBRATION_EDIT_BODY},
                                {StrId::STR_C4_CALIBRATION_CORNERS_TITLE, StrId::STR_C4_CALIBRATION_CORNERS_BODY},
                                {StrId::STR_C4_CALIBRATION_RESET_TITLE, StrId::STR_C4_CALIBRATION_RESET_BODY},
                                {StrId::STR_C4_CALIBRATION_FAILED_TITLE, StrId::STR_C4_CALIBRATION_FAILED_BODY},
                                {StrId::STR_C4_LINES_TITLE, StrId::STR_C4_LINES_BODY},
                                {StrId::STR_C4_SHORTCUTS_TITLE, StrId::STR_C4_SHORTCUTS_BODY},
                                {StrId::STR_C4_SHORTCUT_CHOICE_TITLE, StrId::STR_C4_SHORTCUT_CHOICE_BODY},
                                {StrId::STR_C4_LIGHT_SCHEDULE_TITLE, StrId::STR_C4_LIGHT_SCHEDULE_BODY},
                                {StrId::STR_C4_LIGHT_CLOCK_TITLE, StrId::STR_C4_LIGHT_CLOCK_BODY},
                                {StrId::STR_C4_LIGHT_TIME_TITLE, StrId::STR_C4_LIGHT_TIME_BODY},
                                {StrId::STR_C4_SAVE_FAILED_TITLE, StrId::STR_C4_SAVE_FAILED_BODY}};
#ifdef SIMULATOR
Rect targets[10];
uint8_t currentScene = 255, currentFocus = 0;
#endif
class SettingsControlActivity final : public Activity {
  ControlPanel panel;
  uint8_t focus = 0;
  mutable char valueText[48]{};
  kit::Frame frame() const { return kit::frame(renderer, mappedInput.hasTouch(), gpio.deviceIsX3()); }
  const char* title() const {
    if (panel.scene() == Scene::LightTime && panel.field()) return tr(STR_C4_TIME_END);
    return I18N.get(copy[unsigned(panel.scene())].title);
  }
  int bodyTop() const {
    auto f = frame();
    return f.content().y + f.unit(26) +
           kit::paragraphHeight(renderer, f, f.content().width, title(), kit::Type::Title) + f.unit(16);
  }
  int rowsTop() const {
    auto f = frame();
    return bodyTop() +
           kit::paragraphHeight(renderer, f, f.content().width, I18N.get(copy[unsigned(panel.scene())].body)) +
           f.unit(22);
  }
  uint8_t rows() const {
    switch (panel.scene()) {
      case Scene::Hub:
        return panel.draft().lightSupported ? 7 : 6;
      case Scene::Display:
        return 3;
      case Scene::Calibration:
        return 6;
      case Scene::CalibrationEdit:
        return 3;
      case Scene::LightTime:
        return 2;
      case Scene::CalibrationCorners:
        return 4;
      case Scene::Lines:
        return 4;
      case Scene::Shortcuts:
        return 3;
      case Scene::ShortcutChoice:
        return 3;
      case Scene::LightSchedule:
        return 4;
      default:
        return 0;
    }
  }
  uint8_t controlActionCount() const {
    switch (panel.scene()) {
      case Scene::Hub:
        return (CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE ? 2 : 1) + CROSSINK_APP_CAP_VERIFIED_UPDATES;
      case Scene::CalibrationEdit:
      case Scene::CalibrationCorners:
      case Scene::LightTime:
      case Scene::CalibrationReset:
      case Scene::CalibrationFailed:
      case Scene::Lines:
      case Scene::Shortcuts:
      case Scene::ShortcutChoice:
      case Scene::LightSchedule:
      case Scene::LightClock:
      case Scene::Calibration:
        return 2;
      default:
        return 1;
    }
  }
  int previewHeight() const {
    return panel.scene() == Scene::Calibration || panel.scene() == Scene::CalibrationEdit ||
                   panel.scene() == Scene::CalibrationCorners
               ? frame().unit(66)
               : 0;
  }
  int rowHeight() const { return frame().unit(panel.scene() == Scene::Calibration ? 45 : 52); }
  int actionTop() const { return rowsTop() + rows() * rowHeight() + previewHeight() + frame().unit(18); }
  TouchActionButtons::Layout controlActions() const {
    return frame().actions(actionTop(), controlActionCount(),
                           panel.scene() != Scene::Hub || !CROSSINK_APP_CAP_VERIFIED_UPDATES);
  }
  Rect control(uint8_t index) const {
    if (index < rows())
      return frame().row(rowsTop() + index * rowHeight(), panel.scene() == Scene::Calibration ? 45 : 52);
    return controlActions().buttons[index - rows()];
  }
  const char* rowLabel(uint8_t index) const {
    static constexpr StrId edges[] = {StrId::STR_TOP, StrId::STR_RIGHT_EDGE, StrId::STR_BOTTOM, StrId::STR_LEFT_EDGE};
    switch (panel.scene()) {
      case Scene::Hub: {
        static constexpr StrId ids[] = {StrId::STR_C4_DISPLAY_TITLE,      StrId::STR_C4_LINES_TITLE,
                                        StrId::STR_C4_SHORTCUTS_TITLE,    StrId::STR_C4_LIGHT_SCHEDULE_TITLE,
                                        StrId::STR_C4_PIN_SETTINGS_TITLE, StrId::STR_C4_CARD_HUB,
                                        StrId::STR_C4_FONT_ASSETS_TITLE};
        return I18N.get(ids[!panel.draft().lightSupported && index >= 3 ? index + 1 : index]);
      }
      case Scene::Display:
        return I18N.get(index == 0 ? StrId::STR_C4_EDGES : index == 1 ? StrId::STR_C4_SUNLIGHT : StrId::STR_C4_REFRESH);
      case Scene::Calibration:
        return index < 4 ? I18N.get(edges[index])
                         : I18N.get(index == 4 ? StrId::STR_C4_CORNERS : StrId::STR_C4_RESTORE);
      case Scene::CalibrationEdit:
        return index == 0 ? I18N.get(edges[panel.field()])
                          : I18N.get(index == 1 ? StrId::STR_C4_DECREASE : StrId::STR_C4_INCREASE);
      case Scene::LightTime:
        return I18N.get(index ? StrId::STR_C4_MINUTE : StrId::STR_C4_HOUR);
      case Scene::CalibrationCorners:
        return I18N.get(index == 0   ? StrId::STR_C4_TOP_CORNERS
                        : index == 1 ? StrId::STR_C4_BOTTOM_CORNERS
                        : index == 2 ? StrId::STR_C4_DECREASE
                                     : StrId::STR_C4_INCREASE);
      case Scene::Lines: {
        static constexpr StrId ids[] = {StrId::STR_OFF, StrId::STR_C4_LIGHT, StrId::STR_C4_MEDIUM, StrId::STR_C4_DARK};
        return I18N.get(ids[index]);
      }
      case Scene::Shortcuts:
        return I18N.get(index == 0   ? StrId::STR_C4_SHORTCUT_BACK
                        : index == 1 ? StrId::STR_C4_SHORTCUT_MENU
                                     : StrId::STR_C4_SHORTCUT_PAGES);
      case Scene::ShortcutChoice:
        return I18N.get(index == 0   ? StrId::STR_C4_GO_HOME
                        : index == 1 ? StrId::STR_C4_READING_MENU
                                     : StrId::STR_C4_NOTHING);
      case Scene::LightSchedule: {
        static constexpr StrId ids[] = {StrId::STR_C4_SCHEDULE, StrId::STR_C4_START, StrId::STR_C4_END,
                                        StrId::STR_C4_WAKE};
        return I18N.get(ids[index]);
      }
      default:
        return "";
    }
  }
  const char* controlRowValue(uint8_t index) const {
    const auto& d = panel.draft();
    switch (panel.scene()) {
      case Scene::Display:
        if (index == 0) return tr(STR_C4_ADJUST);
        if (index == 1)
          return I18N.get(!d.sunlightSupported ? StrId::STR_HOME_UNAVAILABLE
                          : d.sunlight         ? StrId::STR_ON
                                               : StrId::STR_OFF);
        if (d.refresh == 5) return tr(STR_OFF);
        {
          static constexpr unsigned pages[] = {1, 5, 10, 15, 30};
          std::snprintf(valueText, sizeof(valueText), tr(STR_C4_EVERY_FORMAT), pages[d.refresh < 5 ? d.refresh : 0]);
          return valueText;
        }
      case Scene::Calibration:
        if (index >= 4) return tr(STR_C4_ADJUST);
        std::snprintf(valueText, sizeof(valueText), tr(STR_C4_NUMBER_FORMAT), unsigned(d.edges[index]));
        return valueText;
      case Scene::CalibrationEdit:
        if (index) return I18N.get(index == 1 ? StrId::STR_C4_MINUS : StrId::STR_C4_PLUS);
        std::snprintf(valueText, sizeof(valueText), tr(STR_C4_NUMBER_FORMAT), unsigned(d.edges[panel.field()]));
        return valueText;
      case Scene::CalibrationCorners:
        if (index >= 2) return I18N.get(index == 2 ? StrId::STR_C4_MINUS : StrId::STR_C4_PLUS);
        std::snprintf(valueText, sizeof(valueText), tr(STR_C4_NUMBER_FORMAT), unsigned(d.corners[index]));
        return valueText;
      case Scene::Shortcuts:
        if (index == 1)
          return I18N.get(d.menuAction == 0 || d.menuAction == 30 ? StrId::STR_C4_READING_MENU : StrId::STR_CUSTOM);
        if (index == 2) return tr(STR_C4_TURN_PAGES);
        return I18N.get(d.backAction == 30   ? StrId::STR_C4_READING_MENU
                        : d.backAction == 26 ? StrId::STR_C4_GO_HOME
                        : d.backAction == 22 ? StrId::STR_C4_QUICK_ACTIONS
                        : d.backAction == 0  ? StrId::STR_C4_NOTHING
                                             : StrId::STR_CUSTOM);
      case Scene::LightSchedule:
        if (index == 0 || index == 3)
          return I18N.get((index == 0 ? d.schedule : d.restoreLight) ? StrId::STR_ON : StrId::STR_OFF);
        {
          const auto time = index == 1 ? d.lightStart : d.lightEnd;
          if (time == 0xffff) return tr(STR_C4_UNSET);
          std::snprintf(valueText, sizeof(valueText), tr(STR_C4_TIME_FORMAT), unsigned(time / 60), unsigned(time % 60));
          return valueText;
        }
      case Scene::LightTime: {
        const auto time = panel.field() ? d.lightEnd : d.lightStart;
        std::snprintf(valueText, sizeof(valueText), tr(STR_C4_NUMBER_FORMAT),
                      unsigned(time == 0xffff ? 0
                               : index        ? time % 60
                                              : time / 60));
        return valueText;
      }
      default:
        return "";
    }
  }
  const char* actionLabel(uint8_t index) const {
    switch (panel.scene()) {
      case Scene::Hub:
#if CROSSINK_APP_CAP_VERIFIED_UPDATES
        if (!index) return tr(STR_C3_UP_MENU_TITLE);
        --index;
#endif
        return I18N.get(!CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE || index ? StrId::STR_BACK
                                                                          : StrId::STR_C4_MORE_SETTINGS);
      case Scene::Calibration:
      case Scene::Lines:
      case Scene::ShortcutChoice:
      case Scene::LightSchedule:
        return I18N.get(index ? StrId::STR_CANCEL : StrId::STR_SAVE);
      case Scene::CalibrationReset:
        return I18N.get(index ? StrId::STR_C4_RESTORE : StrId::STR_C4_KEEP_CHANGES);
      case Scene::CalibrationFailed:
        return I18N.get(index ? StrId::STR_CANCEL : StrId::STR_RETRY);
      case Scene::Shortcuts:
        return I18N.get(index ? StrId::STR_BACK : StrId::STR_EDIT);
      case Scene::LightClock:
        return I18N.get(index ? StrId::STR_C4_LEAVE_OFF : StrId::STR_C4_SET_TIME);
      case Scene::CalibrationEdit:
      case Scene::CalibrationCorners:
      case Scene::LightTime:
        return I18N.get(index ? StrId::STR_CANCEL : StrId::STR_C4_DONE);
      default:
        return tr(STR_BACK);
    }
  }
  bool validControlFocus(uint8_t index) const { return panel.scene() != Scene::Shortcuts || index == 0 || index >= 3; }
  void activateControl(uint8_t index) {
    if (panel.scene() == Scene::Hub && index == (panel.draft().lightSupported ? 6 : 5)) {
      showFontAssets(renderer, mappedInput);
      return;
    }
    if (panel.scene() == Scene::Hub && index == (panel.draft().lightSupported ? 5 : 4)) {
      showCardControls(renderer, mappedInput);
      return;
    }
    if (panel.scene() == Scene::Hub && index == (panel.draft().lightSupported ? 4 : 3)) {
      showSettingsSecurity(renderer, mappedInput);
      return;
    }
    if (panel.scene() == Scene::Hub && index >= rows()) {
#if CROSSINK_APP_CAP_VERIFIED_UPDATES
      if (index == rows()) {
        showUpdates(renderer, mappedInput);
        return;
      }
      --index;
#endif
#if CROSSINK_APP_CAP_NATIVE_SETTINGS_ESCAPE
      if (index == rows())
        activityManager.goToSettings();
      else
        panel.back();
#else
      panel.back();
#endif
      return;
    }
    if (panel.scene() == Scene::LightClock && index == 0) {
      auto clock = makeUniqueNoThrow<ClockSyncActivity>(renderer, mappedInput);
      if (!clock) {
        LOG_ERR("BSC4", "Clock screen allocation failed");
        return;
      }
      activityManager.pushActivity(std::move(clock));
      return;
    }
    const auto before = panel.scene();
    panel.activateControlPanel(index);
    if (before != panel.scene()) focus = 0;
  }

 public:
  SettingsControlActivity(GfxRenderer& renderer, MappedInputManager& input)
      : Activity("BookSync device settings", renderer, input), panel(homeLibrary()) {}
  void onEnter() override {
    Activity::onEnter();
    RenderLock lock;
    if (!enterSettingsControls(renderer)) {
      finish();
      return;
    }
    panel.enterControlsPanel();
    requestUpdate();
  }
  void onExit() override {
    panel.retireControlsPanel();
    leaveSettingsControls();
    Activity::onExit();
  }
  bool allowGlobalHomeSwipeGesture() const override { return false; }
  void loop() override {
    if (!networkDisplayReady()) return;
    RenderLock lock;
    bool changed = workSettingsControls(renderer);
    changed = panel.pollControlsPanel() || changed;
    if (!panel.live()) {
      finish();
      return;
    }
    const auto before = panel.scene();
    int x = 0, y = 0;
    const bool tap = mappedInput.wasScreenTapped(x, y);
    auto hit = [x, y](Rect r) { return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height; };
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tap && hit(frame().back()))) {
      panel.back();
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Down))) {
      do {
        focus = (focus + 1) % (rows() + controlActionCount());
      } while (!validControlFocus(focus));
      changed = true;
    } else if (mappedInput.wasReleased(mappedInput.menuButton(MappedInputManager::Button::Up))) {
      do {
        focus = (focus + rows() + controlActionCount() - 1) % (rows() + controlActionCount());
      } while (!validControlFocus(focus));
      changed = true;
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      activateControl(focus);
      changed = true;
    } else if (tap)
      for (uint8_t i = 0; i < rows() + controlActionCount(); ++i)
        if (validControlFocus(i) && hit(control(i))) {
          activateControl(i);
          changed = true;
          break;
        }
    if (before != panel.scene()) focus = 0;
    if (!panel.live())
      finish();
    else if (changed)
      requestUpdate();
  }
  void render(RenderLock&&) override {
    if (!panel.live()) return;
#ifdef SIMULATOR
    currentScene = uint8_t(panel.scene());
    currentFocus = focus;
    for (auto& r : targets) r = Rect{};
    for (uint8_t i = 0; i < rows() + controlActionCount(); ++i) targets[i] = control(i);
#endif
    renderer.clearScreen();
    const auto f = frame();
    const auto c = f.content();
    kit::header(renderer, f, tr(STR_C4_SUBTITLE));
    const bool error = panel.scene() == Scene::CalibrationFailed || panel.scene() == Scene::SaveFailed;
    kit::section(renderer, f, Rect{c.x, c.y, c.width, f.unit(16)},
                 I18N.get(error                                      ? StrId::STR_C4_ATTENTION
                          : panel.scene() == Scene::CalibrationReset ? StrId::STR_C4_CHOICE
                          : panel.scene() == Scene::LightClock       ? StrId::STR_C4_NEXT_STEPS
                          : panel.scene() == Scene::CalibrationEdit || panel.scene() == Scene::CalibrationCorners ||
                                  panel.scene() == Scene::LightTime
                              ? StrId::STR_C4_ENTER_DETAILS
                              : StrId::STR_C4_READY));
    kit::paragraph(renderer, f, Rect{c.x, c.y + f.unit(26), c.width, f.unit(100)}, title(), kit::Type::Title);
    kit::paragraph(renderer, f, Rect{c.x, bodyTop(), c.width, f.unit(100)},
                   I18N.get(copy[unsigned(panel.scene())].body));
    for (uint8_t i = 0; i < rows(); ++i) {
      const bool selected = panel.scene() == Scene::Lines            ? i == panel.draft().lines
                            : panel.scene() == Scene::ShortcutChoice ? panel.draft().backAction == (i == 0   ? 26
                                                                                                    : i == 1 ? 30
                                                                                                             : 0)
                                                                     : false;
      char numbered[128];
      const char* label = rowLabel(i);
      if (f.textDevice) {
        std::snprintf(numbered, sizeof(numbered), tr(STR_REMINDER_NUMBERED_FORMAT), unsigned(i + 1), label);
        label = numbered;
      }
      kit::row(renderer, f, control(i), label, controlRowValue(i), !f.touch && focus == i, false, selected);
    }
    if (previewHeight()) {
      const auto& d = panel.draft();
      renderer.drawRect(d.edges[3], d.edges[0], renderer.getScreenWidth() - d.edges[3] - d.edges[1],
                        renderer.getScreenHeight() - d.edges[0] - d.edges[2], 1);
      const Rect r{c.x, rowsTop() + rows() * rowHeight(), c.width, previewHeight()};
      renderer.drawRect(r.x + 4, r.y + 4, r.width - 8, r.height - 8, 1);
      kit::text(renderer, f, r, tr(STR_C4_PREVIEW), kit::Type::Caption, true);
    }
    const char* labels[3] = {actionLabel(0), actionLabel(1), actionLabel(2)};
    kit::drawActions(renderer, f, controlActions(), labels, 0, focus >= rows() ? focus - rows() : -1);
    kit::footer(renderer, f, title(), f.touch ? tr(STR_BOOKSYNC_FOOTER_HINT) : tr(STR_SERIES_BUTTON_HINT),
                tr(STR_C4_VERSION));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  }
};
static_assert(sizeof(SettingsControlActivity) <= 768);
}  // namespace
void showDeviceSettings(GfxRenderer& renderer, MappedInputManager& input) {
  // One bounded activity allocation, <=768 bytes. Its draft survives multiple
  // frames; a stack object cannot outlive navigation. No task or framebuffer.
  auto screen = makeUniqueNoThrow<SettingsControlActivity>(renderer, input);
  if (!screen) {
    LOG_ERR("BSC4", "Device settings allocation failed");
    return;
  }
  activityManager.pushActivity(std::move(screen));
}
#ifdef SIMULATOR
bool settingsControlCenter(uint8_t index, int& x, int& y) {
  RenderLock lock;
  if (index >= 10 || !targets[index].width) return false;
  x = targets[index].x + targets[index].width / 2;
  y = targets[index].y + targets[index].height / 2;
  return true;
}
uint8_t settingsControlFocus() {
  RenderLock lock;
  return currentFocus;
}
uint8_t settingsControlScene() {
  RenderLock lock;
  return currentScene;
}
#endif
}  // namespace booksync
